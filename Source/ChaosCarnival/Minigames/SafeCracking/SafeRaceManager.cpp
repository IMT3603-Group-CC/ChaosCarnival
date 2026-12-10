#include "SafeRaceManager.h"
#include "Audio/GameSounds.h"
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
	Intro = FText::FromString(TEXT("Be the first to crack your safe."));
	Controls = FText::FromString(TEXT("A / Left or D / Right: turn dial\nEnter: confirm"));
	Instructions = FText::FromString(FString::Printf(TEXT("Follow the turn direction for each lock. Press Enter on the loudest click. A miss costs %d seconds. First to lock three numbers wins."), SafeRules::MissPenaltySeconds));
	PawnClass = ASafeCrackingPawn::StaticClass();
	for (int32 I = 0; I < SafeRules::MaxPlayers; ++I) SpawnPoints.Add(FTransform(FRotator::ZeroRotator, FVector(-260, (I - 1.5) * 450, 100)));
}

FTransform ASafeRaceManager::GetSpawnTransform(int32 PlayerIndex) const
{
	if (!Safes.IsValidIndex(PlayerIndex) || !IsValid(Safes[PlayerIndex]))
	{
		return Super::GetSpawnTransform(PlayerIndex);
	}

	const ACrackableSafe* Safe = Safes[PlayerIndex];
	const FRotator Facing(0.f, Safe->GetActorRotation().Yaw, 0.f);
	return FTransform(Facing, Safe->GetActorLocation() + Facing.RotateVector(FVector(-153.f, 10.f, 90.f)));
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
	if (!SafeRules::SupportsPlayerCount(Participants.Num()) || Safes.Num() < Participants.Num()) { Finalize(INDEX_NONE); return; }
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
	StartTime = Now() + 3;
	OnRep_StartTime();
	for (int32 I = 0; I < Participants.Num(); ++I)
	{
		auto* Pawn = CastChecked<ASafeCrackingPawn>(Participants[I]->GetPawn());
		FSafeStanding& Row = Standings.AddDefaulted_GetRef();
		Row.Name = Participants[I]->GetPlayerName(); Row.Slot = I; Row.Rank = I + 1;
		Secrets[I] = FSafeSecret();
		FSafeSecret& Secret = Secrets[I]; Secret.Pawn = Pawn;
		Secret.InitializeCombination(Offset + I * 23, Legs);
		Pawn->Race = this; Pawn->Slot = I;
		if (bStandalone) Pawn->SetActorTransform(GetSpawnTransform(I));
		Pawn->ClientInitializeSession(this, I, Secret.Dial);
		Row.Status = ESafeStatus::Ready;
		Row.Deadline = StartTime + SafeRules::Duration;
		Pawn->SetCracking(true);
	}
	Phase = ESafeRacePhase::Countdown;
	ForceNetUpdate();
}

void ASafeRaceManager::OnRep_StartTime()
{
	if (StartTime > 0.0)
	{
		UGameSounds::PlayCountdown(this, StartTime);
	}
}

int32 ASafeRaceManager::FindSlot(const ASafeCrackingPawn* Pawn) const
{
	for (int32 I = 0; I < Standings.Num(); ++I) if (Secrets[I].Pawn.Get() == Pawn) return I;
	return INDEX_NONE;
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
	S.AdvanceDial(Time);
	// Reliable confirmations may arrive after newer unreliable rotation updates.
	// Separate sequence windows preserve the confirmation without rewinding held input.
	if (!Confirm || Sequence > S.RotationSequence)
	{
		S.Rotation = Rotation; S.LastInput = Time; S.RotationSequence = Sequence;
	}
	if (Confirm) ResolveConfirmation(I, Time);
}

void ASafeRaceManager::ResolveConfirmation(int32 I, double Time)
{
	auto& S = Secrets[I];
	auto& Row = Standings[I];
	if (Time - S.LastConfirm < .25) return;
	S.LastConfirm = Time;
	const ESafeLockResult Result = S.TryUnlockStage(Row.Stage);
	S.Pawn->ClientConfirmation(Result, Row.Stage);
	if (Result == ESafeLockResult::Locked)
	{
		++Row.Stage;
		Row.StageTime = Time;
		Rank();
		if (Row.Stage == 3) { Finalize(I); return; }
	}
	else
	{
		Row.Deadline -= SafeRules::MissPenaltySeconds;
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
		TryStartStandaloneRace();
		return;
	}
	if (Phase >= ESafeRacePhase::Finished) return;
	const double Time = Now();
	if (Phase == ESafeRacePhase::Countdown && Time >= StartTime)
	{
		ActivateRace(Time);
	}
	UpdateCompetitors(Time);
}

void ASafeRaceManager::TryStartStandaloneRace()
{
	const auto* Mode = GetWorld()->GetAuthGameMode<ASafeRaceGameMode>();
	if (!Mode) return;
	TArray<AChaosCarnivalPlayerState*> Participants;
	for (TActorIterator<ASafeCrackingPawn> It(GetWorld()); It; ++It)
		if (auto* PS = It->GetPlayerState<AChaosCarnivalPlayerState>()) Participants.Add(PS);
	if (Participants.Num() == Mode->GetRacePlayerCount() && !IsRunning()) { bStandalone = true; StartMinigame(Participants); }
}

void ASafeRaceManager::ActivateRace(double Time)
{
	Phase = ESafeRacePhase::Active;
	for (int32 I = 0; I < Standings.Num(); ++I)
	{
		if (Standings[I].Status == ESafeStatus::Ready) Standings[I].Status = ESafeStatus::Cracking;
		Secrets[I].IntegratedAt = Time;
	}
	ForceNetUpdate();
}

void ASafeRaceManager::UpdateCompetitors(double Time)
{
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
		++Active;
		S.AdvanceDial(Time);
		S.Pawn->ClientFeedback(S.Dial, S.GetProximity(Row.Stage));
	}
	if (Phase == ESafeRacePhase::Active && Active == 0) Finalize(INDEX_NONE);
}

void ASafeRaceManager::Finalize(int32 Slot)
{
	if (!HasAuthority() || Phase >= ESafeRacePhase::Finished) return;
	// Commit before rewards, callbacks or visuals: a second completion cannot enter this transaction.
	FinishedTime = Now(); Phase = ESafeRacePhase::Finished; WinnerSlot = Slot;
	// If nobody opens a safe, keep the final ranks for display but clear the race's payouts.
	if (Slot != INDEX_NONE) { Standings[Slot].Status = ESafeStatus::Winner; Safes[Slot]->Open(); }
	else PlacementRewards.Empty();
	Rank();
	const auto Participants = GetPlayers();
	for (int32 I = 0; I < Standings.Num(); ++I)
	{
		auto& Row = Standings[I]; Secrets[I].Rotation = 0;
		if (Row.Status == ESafeStatus::Cracking || Row.Status == ESafeStatus::Ready || Row.Status == ESafeStatus::Waiting) Row.Status = ESafeStatus::Finished;
		if (Participants.IsValidIndex(I)) SetScore(Participants[I], 5 - Row.Rank);
		// Standalone races pay each player here. During a board game the minigame manager grants the rewards.
		if (bStandalone && Slot != INDEX_NONE && Participants.IsValidIndex(I) && IsValid(Participants[I]))
		{
			auto* PS = Participants[I];
			const auto Reward = GetRewardForPlacement(Row.Rank);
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
