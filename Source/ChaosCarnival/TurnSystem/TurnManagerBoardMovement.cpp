#include "TurnManager.h"
#include "Tiles/TileManager.h"
#include "Monsters/BoardMonsterManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "TurnSystem/BoardPathTypes.h"

bool ATurnManager::MoveActivePlayerAlongBoard(int32 Steps)
{
	if (GetNetMode() == NM_Client || !HasAuthority() ||
		GetCurrentPhase() != ETurnPhase::Moving ||
		Steps <= 0 || !PendingPathChoices.IsEmpty() || GetWorldTimerManager().IsTimerActive(BoardMovementTimer))
	{
		return false;
	}

	const int32 Index = GetActivePlayerIndex();

	if (!RegisteredPlayers.IsValidIndex(Index))
	{
		return false;
	}

	APlayerController* PC = RegisteredPlayers[Index];
	if (!IsValid(PC) || !IsValid(PC->GetPawn()))
	{
		return false;
	}

	AChaosCarnivalPlayerState* PS =
		PC->GetPlayerState<AChaosCarnivalPlayerState>();

	if (!PS || !IsValid(PS->CurrentTile))
	{
		return false;
	}

	PendingMovementSteps = Steps;
	// The first step may wait longer than the rest, e.g. for the camera to come back from the slot machine.
	const float FirstStepDelay = MoveStartDelay > 0.0f ? MoveStartDelay : TileStepInterval;
	GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::StartNextTile,
		FMath::Max(0.05f, FirstStepDelay), false);
	return true;
}

FVector ATurnManager::GetHeadingIntoCurrentTile(int32 PlayerIndex) const
{
	const AChaosCarnivalPlayerState* PS = GetBoardPlayerState(PlayerIndex);
	AActor* CurrentTile = PS ? PS->CurrentTile.Get() : nullptr;
	AActor* PreviousTile = PS ? PS->PreviousTile.Get() : nullptr;

	// Only a previous tile that links to the current one tells which way the player came in.
	if (IsValid(CurrentTile) && IsValid(PreviousTile) && FBoardTileLinks::GetNextTiles(PreviousTile).Contains(CurrentTile))
	{
		const FVector Heading = (CurrentTile->GetActorLocation() - PreviousTile->GetActorLocation()).GetSafeNormal2D();
		if (!Heading.IsNearlyZero())
		{
			return Heading;
		}
	}

	// No previous tile yet, e.g. before the player's first step: the way the pawn faces.
	const APlayerController* PC = RegisteredPlayers.IsValidIndex(PlayerIndex) ? RegisteredPlayers[PlayerIndex].Get() : nullptr;
	const APawn* Pawn = IsValid(PC) ? PC->GetPawn() : nullptr;
	return IsValid(Pawn) ? FRotator(0.f, Pawn->GetActorRotation().Yaw, 0.f).Vector() : FVector::ZeroVector;
}

FVector ATurnManager::GetTileStandingLocation(AActor* Tile, int32 PlayerIndex) const
{
	FVector Location = Tile->GetActorLocation() + FVector(0, 0, PawnHeightOffset);
	// Include the arriving player even before CurrentTile is updated.
	int32 Occupants = 1;
	int32 Position = 0;
	for (int32 Index = 0; Index < RegisteredPlayers.Num(); ++Index)
	{
		const auto* State = GetBoardPlayerState(Index);
		if (Index != PlayerIndex && State && State->CurrentTile == Tile && IsValid(RegisteredPlayers[Index]->GetPawn()))
		{
			++Occupants;
			if (Index < PlayerIndex) ++Position;
		}
	}
	if (Occupants == 4)
	{
		Location.X += Position % 2 == 0 ? -50.f : 50.f;
		Location.Y += Position < 2 ? -50.f : 50.f;
	}
	else if (Occupants == 3)
	{
		const FVector Triangle[] = {{0, -50, 0}, {-43.3, 25, 0}, {43.3, 25, 0}};
		Location += Triangle[Position];
	}
	else
	{
		// Space the occupied seats evenly along a line through the tile center.
		Location.X += (Position - (Occupants - 1) * 0.5f) * 65.f;
	}
	return Location;
}

void ATurnManager::RefreshTilePositions(AActor* Tile)
{
	if (!IsValid(Tile)) return;
	for (int32 Index = 0; Index < RegisteredPlayers.Num(); ++Index)
	{
		const auto* State = GetBoardPlayerState(Index);
		if (!State || State->CurrentTile != Tile) continue;
		APawn* Pawn = RegisteredPlayers[Index]->GetPawn();
		if (!IsValid(Pawn) || Pawn == MovingPawn) continue;
		auto* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
		// A knocked-back pawn lands on its spot by itself.
		if (Movement && Movement->IsKnockedBack()) continue;
		const FVector Location = GetTileStandingLocation(Tile, Index);
		if (!Pawn->GetActorLocation().Equals(Location))
		{
			Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
			// Publish the new resting position without changing the player's facing.
			if (Movement)
			{
				Movement->StopTravel(false);
			}
		}
	}
}

void ATurnManager::StartNextTile()
{
	if (IsValid(MovementDestination)) return;
	if (GetNetMode() == NM_Client || CurrentPhase != ETurnPhase::Moving || PendingMovementSteps <= 0)
	{
		GetWorldTimerManager().ClearTimer(BoardMovementTimer);
		return;
	}

	const int32 Index = GetActivePlayerIndex();
	APlayerController* PC = RegisteredPlayers.IsValidIndex(Index) ? RegisteredPlayers[Index].Get() : nullptr;
	APawn* Pawn = IsValid(PC) ? PC->GetPawn() : nullptr;
	AChaosCarnivalPlayerState* PS = IsValid(PC) ? PC->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
	const TArray<AActor*> Choices = IsValid(PS) ? FBoardTileLinks::GetNextTiles(PS->CurrentTile) : TArray<AActor*>();
	AActor* Destination = Choices.Contains(SelectedNextTile) ? SelectedNextTile.Get() : nullptr;
	SelectedNextTile = nullptr;
	if (!IsValid(Destination) && Choices.Num() > 1 && IsValid(Pawn))
	{
		AChaosCarnivalPlayerController* BoardPC = Cast<AChaosCarnivalPlayerController>(PC);
		if (!BoardPC || Choices.Num() > 9)
		{
			UE_LOG(LogTemp, Error, TEXT("Board path choice requires ChaosCarnivalPlayerController and at most nine paths."));
			FinishBoardMovement();
			return;
		}
		GetWorldTimerManager().ClearTimer(BoardMovementTimer);
		PendingPathChoices = Choices;
		TArray<FString> Labels;
		for (AActor* Tile : Choices)
		{
			Labels.Add(Tile->GetName());
		}
		// Left, Straight and Right are measured from the fork tile along the way the player walked in, not from the
		// board camera (it keeps one angle all game) or the pawn's corner of the tile. So "Straight" is the path ahead,
		// and every player gets the same labels at this fork.
		const FVector ForkLocation = PS->CurrentTile->GetActorLocation();
		const FVector HeadingRight =
			FRotator(0.f, GetHeadingIntoCurrentTile(Index).Rotation().Yaw, 0.f).RotateVector(FVector::RightVector);

		// The tiles are placed in the level, so clients can resolve them.
		BoardPC->ClientOfferBoardPaths(Labels, Choices, ForkLocation, HeadingRight, Index, ++PathChoiceRequestId);
		UE_LOG(LogTemp, Log, TEXT("Board player %d choosing between %d paths; %d steps remain."), Index + 1, Choices.Num(), PendingMovementSteps);
		return;
	}
	if (!IsValid(Destination) && Choices.Num() == 1)
	{
		Destination = Choices[0];
	}
	if (!IsValid(Pawn) || !IsValid(Destination))
	{
		UE_LOG(LogTemp, Warning, TEXT("Board movement stopped for player %d: pawn missing or end of tile links."), Index + 1);
		FinishBoardMovement();
		return;
	}

	UBoardPawnMovementComponent* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
	if (!Movement)
	{
		FinishBoardMovement();
		return;
	}
	MovingPawn = Pawn;
	MovementDestination = Destination;
	Movement->StartTravel(GetTileStandingLocation(Destination, Index), TileStepInterval);
	GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::CompleteTileStep,
		FMath::Max(0.05f, TileStepInterval), false);
}

void ATurnManager::CompleteTileStep()
{
	if (GetNetMode() == NM_Client) return;
	AChaosCarnivalPlayerState* PS = GetBoardPlayerState(ActivePlayerIndex);
	if (!IsValid(MovingPawn) || !IsValid(MovementDestination) || !IsValid(PS))
	{
		FinishBoardMovement();
		return;
	}
	UBoardPawnMovementComponent* Movement = MovingPawn->FindComponentByClass<UBoardPawnMovementComponent>();
	if (!FBoardTileLinks::IsWalkable(MovementDestination))
	{
		MovingPawn->SetActorLocation(GetTileStandingLocation(PS->CurrentTile, ActivePlayerIndex));
		if (Movement) Movement->StopTravel(false);
		MovingPawn = nullptr;
		MovementDestination = nullptr;
		StartNextTile();
		return;
	}
	const bool bExitingPortal = Movement && Movement->IsPortalTravel();
	if (Movement) Movement->StopTravel(true);

	// A roll pays for entering the west tile. The gate animation completes that same step at the exit.
	if (!bExitingPortal && Movement && IsValid(TileManager) && TileManager->IsPortalEntrance(MovementDestination))
	{
		PS->PreviousTile = PS->CurrentTile;
		PS->CurrentTile = MovementDestination;
		if (IsValid(MonsterManager)) MonsterManager->ReachedTile(PS->CurrentTile);
		RefreshTilePositions(PS->PreviousTile);
		RefreshTilePositions(PS->CurrentTile);
		PS->ForceNetUpdate();
		const FBoardPortal& Portal = TileManager->Portal;
		MovementDestination = Portal.ExitTile;
		Movement->StartPortalTravel(Portal.EntranceGate->GetActorLocation(), Portal.ExitGate->GetActorLocation(),
			GetTileStandingLocation(Portal.ExitTile, ActivePlayerIndex));
		GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::CompleteTileStep,
			UBoardPawnMovementComponent::PortalDuration, false);
		return;
	}
	// Remembered so the labels at the next fork know which way the player came in.
	PS->PreviousTile = PS->CurrentTile;
	PS->CurrentTile = MovementDestination;
	MovementDestination = nullptr;
	if (MonsterManager) MonsterManager->ReachedTile(PS->CurrentTile);
	MovingPawn = nullptr;
	RefreshTilePositions(PS->PreviousTile);
	RefreshTilePositions(PS->CurrentTile);
	PS->ForceNetUpdate();
	--PendingMovementSteps;
	if (PendingMovementSteps == 0)
	{
		FinishBoardMovement();
	}
	else
	{
		GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::StartNextTile,
			0.05f, false);
	}
}

void ATurnManager::FinishBoardMovement()
{
	CancelBoardMovement();
	OnMovementFinished();
}

void ATurnManager::CancelBoardMovement()
{
	GetWorldTimerManager().ClearTimer(BoardMovementTimer);
	if (IsValid(MovingPawn))
	{
		if (UBoardPawnMovementComponent* Movement = MovingPawn->FindComponentByClass<UBoardPawnMovementComponent>())
		{
			Movement->StopTravel(false);
		}
	}
	MovingPawn = nullptr;
	MovementDestination = nullptr;
	if (!PendingPathChoices.IsEmpty() && RegisteredPlayers.IsValidIndex(ActivePlayerIndex))
	{
		if (AChaosCarnivalPlayerController* BoardPC = Cast<AChaosCarnivalPlayerController>(RegisteredPlayers[ActivePlayerIndex]))
		{
			BoardPC->ClientClearBoardPaths();
		}
	}
	PendingPathChoices.Reset();
	SelectedNextTile = nullptr;
	PendingMovementSteps = 0;
}

bool ATurnManager::ChooseBoardPath(APlayerController* RequestingPlayer, int32 ChoiceIndex, int32 RequestId)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || CurrentPhase != ETurnPhase::Moving
		|| !RegisteredPlayers.IsValidIndex(ActivePlayerIndex)
		|| RegisteredPlayers[ActivePlayerIndex] != RequestingPlayer
		|| RequestId != PathChoiceRequestId || !PendingPathChoices.IsValidIndex(ChoiceIndex)
		|| !IsValid(PendingPathChoices[ChoiceIndex]))
	{
		return false;
	}
	SelectedNextTile = PendingPathChoices[ChoiceIndex];
	PendingPathChoices.Reset();
	if (AChaosCarnivalPlayerController* BoardPC = Cast<AChaosCarnivalPlayerController>(RequestingPlayer))
	{
		BoardPC->ClientClearBoardPaths();
	}
	GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::StartNextTile,
		FMath::Max(0.05f, TileStepInterval), false);
	return true;
}
