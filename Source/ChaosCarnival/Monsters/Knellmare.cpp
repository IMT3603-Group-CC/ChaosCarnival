#include "Monsters/BoardMonster.h"
#include "Monsters/BoardMonsterManager.h"
#include "TurnSystem/TurnManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/PointLightComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

AKnellmare::AKnellmare()
{
	MonsterName = NSLOCTEXT("Monsters", "Knellmare", "Knellmare");
	ConfigureArt(TEXT("Knellmare"), TEXT("Knellmare"), TEXT("_Gallop"), TEXT("_Headbutt"), TEXT("_Paw"));
	Aura->SetLightColor(FLinearColor(1, .38f, .02f));
	ImpactShake = UMonsterImpactShake::StaticClass();
	Impact = LoadObject<USoundBase>(nullptr, TEXT("/Game/Minigames/HighStriker/Sounds/S_HighStriker_Launch"));
}

void AKnellmare::Act()
{
	if (State == EMonsterState::Spawning)
	{
		Manager->Notify(FText::Format(
		    NSLOCTEXT("Monsters", "ChargeWarning", "Knellmare is lining up a charge at {0}!"), GetTargetLabel()));
		Wait(.85f);
		return;
	}
	Visited.Reset();
	RunUp = 0;
	Speed = FMath::Min(180.f, FMath::Max(1.f, Manager->ChargeMaxSpeed));
	Wait(.02f);
}

void AKnellmare::Think()
{
	if (!Manager || Manager->ActiveMonster != this)
		return;
	if (State == EMonsterState::Spawning)
	{
		SetState(EMonsterState::LiningUp);
		Manager->FinishAction();
		return;
	}
	if (State == EMonsterState::LaunchingPlayer)
	{
		// The launch timer can expire before the pawn's final movement tick.
		auto* Target = Manager->Turns->GetBoardPlayerState(TargetIndex);
		APawn* Pawn = Target ? Target->GetPawn() : nullptr;
		auto* Travel = IsValid(Pawn) ? Pawn->FindComponentByClass<UBoardPawnMovementComponent>() : nullptr;
		if (Travel && Travel->IsKnockedBack()) Travel->StopTravel(true);
		Withdraw();
		return;
	}
	if (!Manager->IsStandingPlayer(TargetIndex))
	{
		Withdraw();
		return;
	}
	auto* Player = Manager->Turns->GetBoardPlayerState(TargetIndex);
	AActor* Goal = Player->CurrentTile;
	if (State == EMonsterState::Headbutting)
	{
		// Select at impact, after the telegraph. Reserve the destination in the board state before playing the hop.
		AActor* Landing = CurrentTile == Goal ? Manager->PickLaunchTile(Goal) : nullptr;
		if (!Landing)
		{
			Manager->Notify(NSLOCTEXT("Monsters", "ChargeMiss", "Knellmare's charge ends without a safe launch."));
			Withdraw();
			return;
		}
		SetState(EMonsterState::LaunchingPlayer);
		MulticastCue(true, false, .82f);
		if (auto* PC = Cast<APlayerController>(Player->GetOwner()))
			PC->ClientStartCameraShake(ImpactShake);
		Manager->Turns->LaunchToTile(TargetIndex, Landing, .72f);
		Manager->Notify(FText::Format(NSLOCTEXT("Monsters", "Launched", "Knellmare launches {0} across the board!"),
		                              FText::FromString(Player->GetPlayerName())));
		Wait(.76f);
		return;
	}
	if (CurrentTile == Goal)
	{
		if (State != EMonsterState::Charging)
		{
			BeginCharge();
			Wait(.12f);
			return;
		}
		SetState(EMonsterState::Headbutting);
		Wait(.24f);
		return;
	}
	const auto Route = Manager->Routes(CurrentTile, nullptr, true, Goal);
	AActor* Next = Route.NextStep(Goal);
	if (!Next || Visited.Contains(Next))
	{
		Manager->Notify(NSLOCTEXT("Monsters", "Obstructed", "Knellmare loses its charging route and retreats."));
		Withdraw();
		return;
	}
	Visited.Add(CurrentTile);
	const float Length = FVector::Distance(CurrentTile->GetActorLocation(), Next->GetActorLocation());
	// Use the segment's average speed for travel time and scale the starting speed to match the previous step.
	const float EndSpeed =
	    FMath::Min(FMath::Max(1.f, Manager->ChargeMaxSpeed),
	               FMath::Sqrt(Speed * Speed + 2 * FMath::Max(1.f, Manager->ChargeAcceleration) * Length));
	const float Duration = 2 * Length / (Speed + EndSpeed);
	const float InitialRatio = 2 * Speed / (Speed + EndSpeed);
	// On a short approach, start charging on the final link so the player still sees the warning before impact.
	if (RunUp >= Manager->ChargeDistance || (Next == Goal && RunUp + Length < Manager->ChargeDistance))
		BeginCharge();
	else
	{
		SetState(EMonsterState::Accelerating);
		const float Remaining = Manager->ChargeDistance - RunUp;
		if (Remaining < Length)
		{
			const float ThresholdSpeed =
			    FMath::Sqrt(FMath::Lerp(Speed * Speed, EndSpeed * EndSpeed, Remaining / Length));
			GetWorldTimerManager().SetTimer(ChargeCue, this, &ThisClass::BeginCharge,
			                                FMath::Max(.02f, 2 * Remaining / (Speed + ThresholdSpeed)), false);
		}
	}
	RunUp += Length;
	Speed = EndSpeed;
	MoveTo(Next, FMath::Max(.05f, Duration), InitialRatio);
}

void AKnellmare::BeginCharge()
{
	if (Manager && Manager->ActiveMonster == this)
		SetState(EMonsterState::Charging);
}

void AKnellmare::Interrupt()
{
	GetWorldTimerManager().ClearTimer(ChargeCue);
	Super::Interrupt();
	Withdraw();
}
