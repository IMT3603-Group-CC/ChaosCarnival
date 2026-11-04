#include "TurnManager.h"
#include "Movement/slotMachineMechanic.h"

ATurnManager::ATurnManager()
{
	// Turn changes happen through function calls, not every frame.
	PrimaryActorTick.bCanEverTick = false;
}

void ATurnManager::BeginPlay()
{
	Super::BeginPlay();

	if (SlotMachineActor)
	{
		SlotMachine = SlotMachineActor->FindComponentByClass<USlotMachineMechanic>();
		if (SlotMachine)
		{
			SlotMachine->OnMoveChosen.AddDynamic(this, &ATurnManager::HandleMoveChosen);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("TurnManager: %s has no SlotMachineMechanic."), *SlotMachineActor->GetName());
		}
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("TurnManager: %s"),
		SlotMachine
			? TEXT("slot machine connected, ActivateSlot spins it.")
			: TEXT("no slot machine connected, slot results must come from OnSlotResult().")
	);

	StartTurn();
}

bool ATurnManager::HasSlotMachine() const
{
	return SlotMachine != nullptr;
}

bool ATurnManager::IsActivePlayer(int32 PlayerIndex) const {
	return PlayerIndex >= 0
		&& PlayerIndex < PlayerCount
		&& PlayerIndex == ActivePlayerIndex;
}

void ATurnManager::SetPhase(ETurnPhase NewPhase)
{
	if (CurrentPhase == NewPhase)
	{
		return;
	}

	CurrentPhase = NewPhase;
	OnPhaseChanged.Broadcast(NewPhase);
}

void ATurnManager::StartTurn() 
{
	// Set the current phase to item choice
	SetPhase(ETurnPhase::ItemChoice);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Round %d: Player %d starting. Waiting for item choice."),
		RoundNumber,
		ActivePlayerIndex + 1
	);

	OnTurnStarted.Broadcast(ActivePlayerIndex, RoundNumber);
}

bool ATurnManager::UseItem(int32 PlayerIndex)
{
	// Check if the player is active
	if (!IsActivePlayer(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Item use rejected: Player %d is not active."),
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
			TEXT("Item use rejected: Not in the item-choice phase.")
		);

		return false;
	}

	// Update the current phase to using item
	SetPhase(ETurnPhase::UsingItem);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d is using an item. Waiting for item use to finish."),
		PlayerIndex + 1
	);

	return true;
}

void ATurnManager::OnItemUseFinished()
{
	// Check if the current phase is using item
	if (CurrentPhase != ETurnPhase::UsingItem)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Item use finish rejected: Not in the using-item phase.")
		);

		return;
	}

	// Update the current phase to waiting for slot result
	SetPhase(ETurnPhase::ReadyForSlot);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d finished using an item. Waiting for slot machine result."),
		ActivePlayerIndex + 1
	);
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
	SetPhase(ETurnPhase::ReadyForSlot);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d skipped item use. Waiting for slot machine result."),
		PlayerIndex + 1
	);

	return true;
}

bool ATurnManager::ActivateSlot(int32 PlayerIndex)
{
	//Check if the player is active
	if (!IsActivePlayer(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot activation rejected: Player %d is not active."),
			PlayerIndex + 1
		);

		return false;
	}

	// Check if the current phase is ready for slot
	if (CurrentPhase != ETurnPhase::ReadyForSlot)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot activation rejected: Not in the ready-for-slot phase.")
		);

		return false;
	}

	// Spin the real slot machine if one is connected. Without one, the result comes from OnSlotResult (e.g. the key tester).
	if (SlotMachine && !SlotMachine->Spin())
	{
		UE_LOG(LogTemp, Warning, TEXT("Slot activation rejected: the slot machine could not spin."));
		return false;
	}

	SetPhase(ETurnPhase::WaitingForSlotResult);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d activated the slot machine. Waiting for slot result."),
		PlayerIndex + 1
	);

	// Notify any listeners that the slot machine has been activated.
	OnSlotRequested.Broadcast(PlayerIndex);
	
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
	SetPhase(ETurnPhase::Moving);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d will move %d steps. Waiting for movement to finish."),
		ActivePlayerIndex + 1,
		Steps
	);
	
	// Tell the movement system to move the player.
	// It calls OnMovementFinished() when the player has finished moving.
	OnMoveRequested.Broadcast(ActivePlayerIndex, Steps);
}

void ATurnManager::HandleMoveChosen(int32 MoveAmount)
{
	OnSlotResult(MoveAmount);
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
	SetPhase(ETurnPhase::ResolvingTile);
	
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
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d ended their turn."),
		ActivePlayerIndex + 1
	);
	
	ActivePlayerIndex++;
	
	// After the last player, either end the game or start a new round.
	if (ActivePlayerIndex >= PlayerCount)
	{
		if (RoundNumber >= MaxRounds)
		{
			EndGame();
			return;
		}

		ActivePlayerIndex = 0;
		RoundNumber++;
	}
	
	PendingMovementSteps = 0;
	StartTurn();
}

void ATurnManager::EndGame()
{
	SetPhase(ETurnPhase::GameOver);
	PendingMovementSteps = 0;

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Game over after %d rounds."),
		RoundNumber
	);

	OnGameOver.Broadcast();
}
