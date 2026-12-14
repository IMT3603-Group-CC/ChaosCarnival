#include "Monsters/BoardMonster.h"
#include "Monsters/BoardMonsterManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "TurnSystem/BoardPathTypes.h"
#include "TurnSystem/TurnManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"

AThornmantle::AThornmantle()
{
	MonsterName = NSLOCTEXT("Monsters", "Thornmantle", "Thornmantle");
	ConfigureArt(TEXT("Thornmantle/Thornmantle"), TEXT("Thornmantle"), nullptr, nullptr, TEXT("_Brace"));
	Body->SetRelativeRotation(FRotator(0, -90, 0));
	Aura->SetLightColor(FLinearColor(.18f, 1, .12f));
	Impact = LoadObject<USoundBase>(nullptr, TEXT("/Game/Minigames/ShrinkingCarousel/Sounds/S_Carousel_Fall"));
}

void AThornmantle::Initialize(ABoardMonsterManager& Board, AActor* Tile, int32 Player)
{
	Super::Initialize(Board, Tile, INDEX_NONE);
	PlaceOnCurrentTile();
	RoundsLeft = FMath::Max(1, Board.BlockingRounds);
	LastCountedRound = Board.Turns->GetRoundNumber();
	SetState(EMonsterState::SelectingTile);
}

void AThornmantle::PlaceOnCurrentTile()
{
	const FVector Location = CurrentTile->GetActorLocation();
	FRotator Facing = GetActorRotation();
	for (const AActor* Next : FBoardTileLinks::GetNextTiles(CurrentTile))
	{
		const FVector Outgoing = (Next->GetActorLocation() - Location).GetSafeNormal2D();
		if (!Outgoing.IsNearlyZero())
		{
			// Thornmantle's snout points along local -Y, so the body's -90 yaw faces it backward on the actor.
			Facing = Outgoing.Rotation();
			break;
		}
	}
	SetActorLocationAndRotation(Location, Facing);
	Movement->StopTravel(false);
}

void AThornmantle::Act()
{
	Wait(.22f);
}

void AThornmantle::Think()
{
	if (State == EMonsterState::SelectingTile)
	{
		SetState(EMonsterState::Moving);
		Wait(.42f);
		return;
	}
	// The reveal and landing pose leave time for the board to change before the closure takes effect.
	if (!Manager->SafeToBlock(CurrentTile, this))
	{
		AActor* Alternative = Manager->PickBlockTile();
		if (!Alternative)
		{
			Withdraw();
			return;
		}
		CurrentTile = Alternative;
		PlaceOnCurrentTile();
	}
	Manager->SetTileBlocked(CurrentTile, true);
	SetState(EMonsterState::Blocking);
	MulticastCue(true, false, .55f);
	if (Manager->SpawnCameraSeconds <= 0.f)
		Manager->Notify(Status());
	Manager->FinishAction();
}

void AThornmantle::Interrupt()
{
	if (State != EMonsterState::Blocking)
		Withdraw();
}

FText AThornmantle::Status() const
{
	return FText::Format(
	    NSLOCTEXT("Monsters", "BlockRemaining",
	              "Thornmantle blocks this route for {0} more full {0}|plural(one=round,other=rounds)."),
	    RoundsLeft);
}

void AThornmantle::RoundEnded(int32 Round)
{
	if (State != EMonsterState::Blocking || Round <= LastCountedRound)
		return;
	LastCountedRound = Round;
	--RoundsLeft;
	ForceNetUpdate();
	if (RoundsLeft == 0)
	{
		Manager->Notify(NSLOCTEXT("Monsters", "Reopened", "Thornmantle retreats. The path is open."));
		Withdraw();
	}
	else
	{
		UpdateStatus();
		Manager->Notify(Status());
	}
}

void AThornmantle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AThornmantle, RoundsLeft);
}
