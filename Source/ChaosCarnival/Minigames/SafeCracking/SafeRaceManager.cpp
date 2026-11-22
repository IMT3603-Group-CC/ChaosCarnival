#include "SafeRaceManager.h"
#include "SafeCrackingPawn.h"
#include "CrackableSafe.h"
#include "SafeRaceGameMode.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ASafeRaceManager::ASafeRaceManager()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	TimeLimit = 0;
	MinigameName = FText::FromString(TEXT("Crack the Safe"));
	Intro = FText::FromString(TEXT("Four safes. One winner."));
	Controls = FText::FromString(TEXT("E: ready\nA / Left: turn left\nD / Right: turn right\nEnter: confirm"));
	Instructions = FText::FromString(TEXT("Listen for the stronger click. Lock three numbers: right, left, right. Wrong guesses cost 3 seconds. First to finish wins."));
	PawnClass = ASafeCrackingPawn::StaticClass();
	PlacementRewards.SetNum(1);
	for (int32 I = 0; I < 4; ++I) SpawnPoints.Add(FTransform(FRotator::ZeroRotator, FVector(-260, (I - 1.5) * 450, 100)));
}

double ASafeRaceManager::Now() const
{
	const AGameStateBase* GS = GetWorld()->GetGameState();
	return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void ASafeRaceManager::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority()) return;
	for (TActorIterator<ACrackableSafe> It(GetWorld()); It; ++It) if (It->GetLevel() == GetLevel()) Safes.Add(*It);
	Safes.Sort([](const ACrackableSafe& A, const ACrackableSafe& B) { return A.Station < B.Station; });
	GetWorldTimerManager().SetTimer(PulseTimer, this, &ASafeRaceManager::Pulse, .1f, true);
}

void ASafeRaceManager::OnMinigameStarted_Implementation()
{
	if (!HasAuthority() || Phase != ESafeRacePhase::WaitingForPlayers) return;
	const auto Participants = GetPlayers();
	if (Participants.Num() != 4 || Safes.Num() != 4) { Finalize(INDEX_NONE); return; }
	TSet<ASafeCrackingPawn*> Unique;
	for (auto* Player : Participants)
	{
		auto* Pawn = Player ? Cast<ASafeCrackingPawn>(Player->GetPawn()) : nullptr;
		if (!Pawn || Unique.Contains(Pawn)) { Finalize(INDEX_NONE); return; }
		Unique.Add(Pawn);
	}
	++Session;
	Standings.Reset();
	// Same travel lengths, distinct starting offsets: no player gets a shorter puzzle.
	const int32 Legs[3] = {FMath::RandRange(22, 35), FMath::RandRange(22, 35), FMath::RandRange(22, 35)};
	const int32 Offset = FMath::RandRange(0, 99);
	for (int32 I = 0; I < 4; ++I)
	{
		auto* Pawn = CastChecked<ASafeCrackingPawn>(Participants[I]->GetPawn());
		FSafeStanding& Row = Standings.AddDefaulted_GetRef();
		Row.Name = Participants[I]->GetPlayerName(); Row.Slot = I; Row.Rank = I + 1;
		Secrets[I] = FSafeSecret();
		FSafeSecret& Secret = Secrets[I]; Secret.Pawn = Pawn;
		Secret.Dial = SafeRules::Wrap(Offset + I * 23);
		float Target = Secret.Dial;
		for (int32 Stage = 0; Stage < 3; ++Stage)
		{
			Target = SafeRules::Wrap(Target + SafeRules::Direction(Stage) * Legs[Stage]);
			Secret.Targets[Stage] = FMath::RoundToInt(Target) % 100;
		}
		Pawn->Race = this; Pawn->Slot = I;
		if (bStandalone) Pawn->SetActorTransform(GetSpawnTransform(I));
		Pawn->ClientInitializeSession(this, I, Secret.Dial);
	}
	Phase = ESafeRacePhase::Preparing;
	ForceNetUpdate();
}

int32 ASafeRaceManager::FindSlot(const ASafeCrackingPawn* Pawn) const
{
	for (int32 I = 0; I < Standings.Num(); ++I) if (Secrets[I].Pawn.Get() == Pawn) return I;
	return INDEX_NONE;
}

void ASafeRaceManager::Ready(ASafeCrackingPawn* Pawn)
{
	if (!HasAuthority() || Phase != ESafeRacePhase::Preparing) return;
	const int32 I = FindSlot(Pawn);
	if (I == INDEX_NONE || !IsValid(Safes[I]) || Standings[I].Status != ESafeStatus::Waiting) return;
	if (FVector::DistSquared(Pawn->GetActorLocation(), Safes[I]->GetActorLocation()) > FMath::Square(360.f)) return;
	Standings[I].Status = ESafeStatus::Ready;
	Pawn->SetCracking(true);
	bool AllReady = true;
	for (const auto& Row : Standings) AllReady &= Row.Status == ESafeStatus::Ready;
	if (AllReady)
	{
		Phase = ESafeRacePhase::Countdown; StartTime = Now() + 3;
		for (auto& Row : Standings) Row.Deadline = StartTime + SafeRules::Duration;
	}
	ForceNetUpdate();
}

void ASafeRaceManager::Integrate(int32 I, double Time)
{
	auto& S = Secrets[I];
	// A lost release cannot leave the dial spinning indefinitely.
	const double Until = FMath::Min(Time, S.LastInput + .35);
	const float Delta = FMath::Max(0.0, Until - S.IntegratedAt) * SafeRules::Speed * S.Rotation;
	S.Dial = SafeRules::Wrap(S.Dial + Delta);
	if (!FMath::IsNearlyZero(Delta)) { S.LastDirection = S.Rotation; S.Travel += FMath::Abs(Delta); }
	S.IntegratedAt = Time;
}

void ASafeRaceManager::Input(ASafeCrackingPawn* Pawn, int32 InSession, uint32 Sequence, int8 Rotation, bool Confirm)
{
	const int32 I = FindSlot(Pawn);
	if (!HasAuthority() || Phase != ESafeRacePhase::Active || InSession != Session || I == INDEX_NONE || FMath::Abs(Rotation) > 1) return;
	if (!IsValid(Safes[I]) || !IsValid(Pawn) || !Pawn->GetController()) { Forfeit(I); return; }
	auto& Row = Standings[I]; auto& S = Secrets[I]; const double Time = Now();
	uint32& LastSequence = Confirm ? S.ConfirmationSequence : S.RotationSequence;
	if (Row.Status != ESafeStatus::Cracking || Sequence <= LastSequence) return;
	LastSequence = Sequence;
	if (Time >= Row.Deadline) { Row.Status = ESafeStatus::Failed; S.Rotation = 0; ForceNetUpdate(); return; }
	Integrate(I, Time);
	// Reliable confirmations may arrive after newer unreliable rotation updates.
	// Separate sequence windows preserve the confirmation without rewinding held input.
	if (!Confirm || Sequence > S.RotationSequence)
	{
		S.Rotation = Rotation; S.LastInput = Time; S.RotationSequence = Sequence;
	}
	if (!Confirm) return;
	if (Time - S.LastConfirm < .25) return;
	S.LastConfirm = Time;
	const bool Correct = S.Travel >= 1.f && S.LastDirection == SafeRules::Direction(Row.Stage)
		&& SafeRules::Distance(S.Dial, S.Targets[Row.Stage]) <= 2.f;
	if (Correct)
	{
		++Row.Stage; Row.StageTime = Time; S.Travel = 0; S.LastDirection = 0;
		Pawn->ClientConfirmation(true);
		Rank();
		if (Row.Stage == 3) { Finalize(I); return; }
	}
	else
	{
		Row.Deadline -= 3;
		Pawn->ClientConfirmation(false);
		if (Time >= Row.Deadline) { Row.Status = ESafeStatus::Failed; S.Rotation = 0; }
	}
	ForceNetUpdate();
}

void ASafeRaceManager::Rank()
{
	TArray<FSafeStanding> Sorted = Standings;
	Sorted.Sort(SafeRules::Before);
	for (int32 I = 0; I < Sorted.Num(); ++I) Standings[Sorted[I].Slot].Rank = I + 1;
}

void ASafeRaceManager::Forfeit(int32 I)
{
	Standings[I].Status = ESafeStatus::Disconnected;
	Secrets[I].Rotation = 0;
	ForceNetUpdate();
}

void ASafeRaceManager::Pulse()
{
	if (Phase == ESafeRacePhase::WaitingForPlayers)
	{
		if (!Cast<ASafeRaceGameMode>(GetWorld()->GetAuthGameMode())) return;
		TArray<AChaosCarnivalPlayerState*> Participants;
		for (TActorIterator<ASafeCrackingPawn> It(GetWorld()); It; ++It)
			if (auto* PS = It->GetPlayerState<AChaosCarnivalPlayerState>()) Participants.Add(PS);
		if (Participants.Num() == 4 && !IsRunning()) { bStandalone = true; StartMinigame(Participants); }
		return;
	}
	if (Phase >= ESafeRacePhase::Finished) return;
	const double Time = Now();
	if (Phase == ESafeRacePhase::Countdown && Time >= StartTime)
	{
		Phase = ESafeRacePhase::Active;
		for (int32 I = 0; I < 4; ++I)
		{
			if (Standings[I].Status == ESafeStatus::Ready) Standings[I].Status = ESafeStatus::Cracking;
			Secrets[I].IntegratedAt = Time;
		}
		ForceNetUpdate();
	}
	int32 Active = 0;
	for (int32 I = 0; I < Standings.Num(); ++I)
	{
		auto& Row = Standings[I]; auto& S = Secrets[I];
		if (Row.Status == ESafeStatus::Disconnected || Row.Status == ESafeStatus::Failed) continue;
		if (!S.Pawn.IsValid() || !S.Pawn->GetController() || !IsValid(Safes[I]))
		{
			Forfeit(I);
			if (Phase != ESafeRacePhase::Active) { Finalize(INDEX_NONE); return; }
			continue;
		}
		if (Phase != ESafeRacePhase::Active) continue;
		if (Time >= Row.Deadline) { Row.Status = ESafeStatus::Failed; S.Rotation = 0; ForceNetUpdate(); continue; }
		++Active; Integrate(I, Time);
		S.Pawn->ClientFeedback(S.Dial, SafeRules::Distance(S.Dial, S.Targets[Row.Stage]) <= 4.f);
	}
	if (Phase == ESafeRacePhase::Active && Active == 0) Finalize(INDEX_NONE);
}

void ASafeRaceManager::Finalize(int32 Slot)
{
	if (!HasAuthority() || Phase >= ESafeRacePhase::Finished) return;
	// Commit before rewards, callbacks or visuals: a second completion cannot enter this transaction.
	FinishedTime = Now(); Phase = ESafeRacePhase::Finished; WinnerSlot = Slot;
	if (Slot != INDEX_NONE) { Standings[Slot].Status = ESafeStatus::Winner; Safes[Slot]->Open(); }
	else PlacementRewards.Empty();
	Rank();
	const auto Participants = GetPlayers();
	for (int32 I = 0; I < Standings.Num(); ++I)
	{
		auto& Row = Standings[I]; Secrets[I].Rotation = 0;
		if (Row.Status == ESafeStatus::Cracking || Row.Status == ESafeStatus::Ready || Row.Status == ESafeStatus::Waiting) Row.Status = ESafeStatus::Finished;
		if (Participants.IsValidIndex(I)) SetScore(Participants[I], 5 - Row.Rank);
	}
	if (bStandalone && Slot != INDEX_NONE)
	{
		if (auto* PS = Secrets[Slot].Pawn->GetPlayerState<AChaosCarnivalPlayerState>())
		{
			const auto Reward = GetRewardForPlacement(1);
			PS->GetTicketComponent()->AddTickets(Reward.Tickets);
			PS->GetJokerCardComponent()->AddJokerCards(Reward.JokerCards);
		}
	}
	ForceNetUpdate();
	GetWorldTimerManager().ClearTimer(PulseTimer);
	GetWorldTimerManager().SetTimer(CleanupTimer, this, &ASafeRaceManager::Cleanup, 7.f, false);
}

void ASafeRaceManager::Cleanup()
{
	Phase = ESafeRacePhase::CleaningUp;
	for (auto& S : Secrets) if (S.Pawn.IsValid()) S.Pawn->SetCracking(false);
	ForceNetUpdate(); FinishMinigame();
}

void ASafeRaceManager::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(PulseTimer); GetWorldTimerManager().ClearTimer(CleanupTimer);
	for (auto& S : Secrets) if (S.Pawn.IsValid()) S.Pawn->SetCracking(false);
	Super::EndPlay(Reason);
}

void ASafeRaceManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASafeRaceManager, Phase); DOREPLIFETIME(ASafeRaceManager, Standings);
	DOREPLIFETIME(ASafeRaceManager, StartTime); DOREPLIFETIME(ASafeRaceManager, WinnerSlot);
	DOREPLIFETIME(ASafeRaceManager, FinishedTime);
	DOREPLIFETIME(ASafeRaceManager, Session); DOREPLIFETIME(ASafeRaceManager, Safes);
}
