#include "TurnManager.h"

ATurnManager::ATurnManager()
{
	// Turn changes happen through function calls, not every frame.
	PrimaryActorTick.bCanEverTick = false;
}

void ATurnManager::BeginPlay()
{
	Super::BeginPlay();
	StartTurn();
}

void ATurnManager::StartTurn() 
{
	// Set the current phase to item choice
	CurrentPhase = ETurnPhase::ItemChoice;

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Round %d: Player %d starts. Waiting for item choice. Press 1 to skip item use."),
		RoundNumber,
		ActivePlayerIndex + 1
	);
}

bool ATurnManager::IsActivePlayer(int32 PlayerIndex) const {
	return PlayerIndex >= 0
		&& PlayerIndex < PlayerCount
		&& PlayerIndex == ActivePlayerIndex;
}

bool ATurnManager::SkipItem(int32 PlayerIndex)
{
	// Check if the player is active
	if (!IsActivePlayer(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Skip rejected: Player %d is not active."),
			PlayerIndex + 1
		);

		return false;
	}
	
	// Check if the current phase is item choice
	if (CurrentPhase != ETurnPhase::ItemChoice)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Skip rejected: Not in the item-choice phase.")
		);

		return false;
	}

	// Update the current phase to waiting for slot result
	CurrentPhase = ETurnPhase::WaitingForSlotResult;

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d skipped item use. Waiting for slot machine result."),
		PlayerIndex + 1
	);

	return true;
}

void ATurnManager::OnSlotResult(int32 Steps) 
{
	// Check if the current phase is waiting for slot result
	if (CurrentPhase != ETurnPhase::WaitingForSlotResult)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot result rejected: Not in the waiting-for-slot-result phase.")
		);

		return;
	}
	
	// Check if the number of steps is valid
	if (Steps <= 0)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot result rejected: Invalid number of steps (%d)."),
			Steps
		);

		return;
	}

	PendingMovementSteps = Steps;
	// Update the current phase to moving
	CurrentPhase = ETurnPhase::Moving;

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d will move %d steps. Waiting for movement to finish."),
		ActivePlayerIndex + 1,
		Steps
	);
	
	//TODO Move the player for real, and check for landing tile effects. 
	// For now just simulate the movement finishing immediately.
}

void ATurnManager::OnMovementFinished()
{
	// Check if the current phase is moving
	if (CurrentPhase != ETurnPhase::Moving)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Movement finish rejected: Not in the moving phase.")
		);

		return;
	}
	
	// Update the current phase to resolving tile effect
	CurrentPhase = ETurnPhase::ResolvingTile;
	
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d finished moving. Resolving landing tile effect."),
		ActivePlayerIndex + 1
	);
	
	//TODO Resolve the landing tile effect for real
}

void ATurnManager::OnTileResolved()
{
	// Check if the current phase is resolving tile effect
	if (CurrentPhase != ETurnPhase::ResolvingTile)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Tile effect resolution rejected: Not in the resolving-tile phase.")
		);

		return;
	}
	
	EndTurn();
}

void ATurnManager::EndTurn()
{
	// Update the current phase to not started
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d ended their turn."),
		ActivePlayerIndex + 1
	);
	
	ActivePlayerIndex++;
	
	// After the last player, go back to the first player and start a new round.
	if (ActivePlayerIndex >= PlayerCount)
	{
		ActivePlayerIndex = 0;
		RoundNumber++;
	}
	
	PendingMovementSteps = 0;
	StartTurn();
}
