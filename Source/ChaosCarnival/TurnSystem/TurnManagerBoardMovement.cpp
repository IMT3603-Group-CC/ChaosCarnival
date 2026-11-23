#include "TurnManager.h"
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
	GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::StartNextTile,
		FMath::Max(0.05f, TileStepInterval), false);
	return true;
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
	AActor* Destination = SelectedNextTile;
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
		// The tiles are placed in the level, so clients can resolve them and work out left and right.
		BoardPC->ClientOfferBoardPaths(Labels, Choices, Index, ++PathChoiceRequestId);
		UE_LOG(LogTemp, Log, TEXT("Board player %d choosing between %d paths; %d steps remain."), Index + 1, Choices.Num(), PendingMovementSteps);
		return;
	}
	if (!IsValid(Destination) && Choices.Num() == 1)
	{
		Destination = Choices[0];
	}
	if (IsValid(Destination) && !Choices.Contains(Destination))
	{
		Destination = nullptr;
	}
	if (!IsValid(Pawn) || !IsValid(Destination))
	{
		UE_LOG(LogTemp, Warning, TEXT("Board movement stopped for player %d: pawn missing or end of tile links."), Index + 1);
		FinishBoardMovement();
		return;
	}

	const FVector Offset(
		(Index % 2 == 0 ? -50.0f : 50.0f),
		(Index < 2 ? -50.0f : 50.0f),
		PawnHeightOffset
	);

	UBoardPawnMovementComponent* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
	if (!Movement)
	{
		FinishBoardMovement();
		return;
	}
	MovingPawn = Pawn;
	MovementDestination = Destination;
	Movement->StartTravel(Destination->GetActorLocation() + Offset, TileStepInterval);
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
	if (UBoardPawnMovementComponent* Movement = MovingPawn->FindComponentByClass<UBoardPawnMovementComponent>())
	{
		Movement->StopTravel(true);
	}
	PS->CurrentTile = MovementDestination;
	MovementDestination = nullptr;
	MovingPawn = nullptr;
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
