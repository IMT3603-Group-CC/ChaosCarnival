#include "PlayerMovement.h"
#include "TurnSystem/TurnManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/UnrealType.h"

UPlayerMovement::UPlayerMovement()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // only ticks while moving
}

/**
 * Connects to the turn manager and puts the player on its start tile.
 */
void UPlayerMovement::BeginPlay()
{
	Super::BeginPlay();

	if (!TurnManager)
	{
		TActorIterator<ATurnManager> It(GetWorld());
		TurnManager = It ? *It : nullptr;
	}

	if (TurnManager)
	{
		TurnManager->OnMoveRequested.AddDynamic(this, &UPlayerMovement::HandleMoveRequested);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement (%s): no TurnManager in the level, call MoveSteps yourself."),
			*GetNameSafe(GetOwner()));
	}

	AActor* Tile = StartTile ? StartTile.Get() : FindNearestTile();
	if (Tile)
	{
		TeleportToTile(Tile);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement (%s): no start tile set and no tile with '%s' found."),
			*GetNameSafe(GetOwner()), *AdjacentTilesPropertyName.ToString());
	}
}

void UPlayerMovement::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (TurnManager)
	{
		TurnManager->OnMoveRequested.RemoveDynamic(this, &UPlayerMovement::HandleMoveRequested);
	}
	Super::EndPlay(EndPlayReason);
}

/**
 * Called by the turn manager after the slot machine choice. Moves this player if it is the one asked for.
 */
void UPlayerMovement::HandleMoveRequested(int32 RequestedPlayerIndex, int32 Steps)
{
	if (RequestedPlayerIndex != PlayerIndex || bIsMoving)
	{
		return;
	}

	bReportToTurnManager = true;
	if (!MoveSteps(Steps))
	{
		bReportToTurnManager = false;
		// Could not move (no tile, dead end, ...). Finish anyway so the turn does not get stuck.
		if (TurnManager)
		{
			TurnManager->OnMovementFinished();
		}
	}
}

bool UPlayerMovement::MoveSteps(int32 Steps)
{
	if (bIsMoving || Steps <= 0 || !GetOwner())
	{
		return false;
	}

	if (!CurrentTile.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement (%s): can't move, the player is not on a tile."),
			*GetNameSafe(GetOwner()));
		return false;
	}

	const TArray<AActor*> NewPath = BuildPath(Steps);
	if (NewPath.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement (%s): %s has no tile to move to."),
			*GetNameSafe(GetOwner()), *GetNameSafe(CurrentTile.Get()));
		return false;
	}

	if (NewPath.Num() < Steps)
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement (%s): dead end, moving %d of %d steps."),
			*GetNameSafe(GetOwner()), NewPath.Num(), Steps);
	}

	Path.Reset();
	for (AActor* Tile : NewPath)
	{
		Path.Add(Tile);
	}

	// Stop character movement from applying gravity/walking while we place the model by hand.
	CharacterMovement = GetOwner()->FindComponentByClass<UCharacterMovementComponent>();
	if (CharacterMovement.IsValid())
	{
		SavedMovementMode = CharacterMovement->MovementMode;
		CharacterMovement->DisableMovement();
	}

	bIsMoving = true;
	SetComponentTickEnabled(true);
	OnMoveStarted.Broadcast(Path.Num());

	StartNextHop();
	return true;
}

void UPlayerMovement::TeleportToTile(AActor* Tile)
{
	if (!Tile || !GetOwner())
	{
		return;
	}

	CurrentTile = Tile;
	PreviousTile = nullptr;
	GetOwner()->SetActorLocation(GetStandLocation(Tile), false, nullptr, ETeleportType::TeleportPhysics);
}

TArray<AActor*> UPlayerMovement::GetAdjacentTiles(const AActor* Tile) const
{
	TArray<AActor*> Result;
	if (!Tile)
	{
		return Result;
	}

	// BP_Tile is a Blueprint, so its AdjacentSpaces array is read by name.
	const FArrayProperty* ArrayProp = FindFProperty<FArrayProperty>(Tile->GetClass(), AdjacentTilesPropertyName);
	const FObjectPropertyBase* InnerProp = ArrayProp ? CastField<FObjectPropertyBase>(ArrayProp->Inner) : nullptr;
	if (!InnerProp)
	{
		return Result;
	}

	FScriptArrayHelper Array(ArrayProp, ArrayProp->ContainerPtrToValuePtr<void>(Tile));
	for (int32 i = 0; i < Array.Num(); ++i)
	{
		if (AActor* Next = Cast<AActor>(InnerProp->GetObjectPropertyValue(Array.GetRawPtr(i))))
		{
			Result.Add(Next);
		}
	}
	return Result;
}

TArray<AActor*> UPlayerMovement::BuildPath(int32 Steps) const
{
	TArray<AActor*> Result;
	AActor* From = PreviousTile.Get();
	AActor* At = CurrentTile.Get();

	for (int32 Step = 0; Step < Steps && At; ++Step)
	{
		AActor* Next = nullptr;
		for (AActor* Candidate : GetAdjacentTiles(At))
		{
			if (Candidate != From && Candidate != At)
			{
				Next = Candidate; // first valid link wins at a fork
				break;
			}
		}

		if (!Next)
		{
			break; // dead end
		}

		Result.Add(Next);
		From = At;
		At = Next;
	}
	return Result;
}

AActor* UPlayerMovement::FindNearestTile() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return nullptr;
	}

	AActor* Nearest = nullptr;
	float NearestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor == Owner || !FindFProperty<FArrayProperty>(Actor->GetClass(), AdjacentTilesPropertyName))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Actor->GetActorLocation(), Owner->GetActorLocation());
		if (DistSq < NearestDistSq)
		{
			NearestDistSq = DistSq;
			Nearest = Actor;
		}
	}
	return Nearest;
}

FVector UPlayerMovement::GetStandLocation(const AActor* Tile) const
{
	FVector Location = Tile->GetActorLocation();

	// Stand on top of the tile's colliding geometry, not at its pivot.
	FVector Origin, Extent;
	Tile->GetActorBounds(true, Origin, Extent);
	if (!Extent.IsNearlyZero())
	{
		Location.Z = Origin.Z + Extent.Z;
	}

	// A character's root is the centre of its capsule, so lift it by half the capsule height.
	if (const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(GetOwner()->GetRootComponent()))
	{
		Location.Z += Capsule->GetScaledCapsuleHalfHeight();
	}

	return Location + StandOffset;
}

void UPlayerMovement::StartNextHop()
{
	AActor* Next = Path.Num() > 0 ? Path[0].Get() : nullptr;
	if (!Next)
	{
		// Path ran out, or the next tile was destroyed mid-move.
		FinishMove();
		return;
	}

	HopStart = GetOwner()->GetActorLocation();
	HopEnd = GetStandLocation(Next);
	HopElapsed = 0.f;
	PauseRemaining = 0.f;

	if (bFaceMoveDirection)
	{
		const FVector Direction = (HopEnd - HopStart).GetSafeNormal2D();
		if (!Direction.IsNearlyZero())
		{
			GetOwner()->SetActorRotation(FRotator(0.f, Direction.Rotation().Yaw, 0.f));
		}
	}
}

void UPlayerMovement::ArriveAtTile()
{
	PreviousTile = CurrentTile;
	CurrentTile = Path[0];
	Path.RemoveAt(0);

	OnTileReached.Broadcast(CurrentTile.Get(), Path.Num());

	if (Path.Num() == 0)
	{
		FinishMove();
	}
	else if (PauseOnTile > 0.f)
	{
		PauseRemaining = PauseOnTile;
	}
	else
	{
		StartNextHop();
	}
}

void UPlayerMovement::FinishMove()
{
	bIsMoving = false;
	Path.Reset();
	SetComponentTickEnabled(false);

	if (CharacterMovement.IsValid())
	{
		CharacterMovement->SetMovementMode(static_cast<EMovementMode>(SavedMovementMode));
		CharacterMovement.Reset();
	}

	OnMoveFinished.Broadcast(CurrentTile.Get());

	if (bReportToTurnManager)
	{
		bReportToTurnManager = false;
		if (TurnManager)
		{
			TurnManager->OnMovementFinished();
		}
	}
}

void UPlayerMovement::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bIsMoving)
	{
		SetComponentTickEnabled(false);
		return;
	}

	// Resting on a tile between hops.
	if (PauseRemaining > 0.f)
	{
		PauseRemaining -= DeltaTime;
		if (PauseRemaining <= 0.f)
		{
			StartNextHop();
		}
		return;
	}

	HopElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(HopElapsed / HopDuration, 0.f, 1.f);

	FVector Location = FMath::Lerp(HopStart, HopEnd, Alpha);
	Location.Z += FMath::Sin(Alpha * PI) * HopHeight;
	GetOwner()->SetActorLocation(Location);

	if (Alpha >= 1.f)
	{
		ArriveAtTile();
	}
}
