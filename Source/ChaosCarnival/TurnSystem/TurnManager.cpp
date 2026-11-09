#include "TurnManager.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Minigames/MinigameManager.h"

/**
 * Sets up the turn manager and initializes the first turn.
 */
ATurnManager::ATurnManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

/**
 * Connects the slot machine and the minigame manager, and starts the first turn
 */
void ATurnManager::BeginPlay()
{
	Super::BeginPlay();

	// Continue with the next round once the players are back from the end-of-round minigame.
	if (MinigameManager)
	{
		MinigameManager->OnMinigameEnded.AddDynamic(this, &ATurnManager::HandleMinigameEnded);
	}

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

/**
 * @return True if a slot machine was found on SlotMachineActor in beginPlay.
 */
bool ATurnManager::HasSlotMachine() const
{
	return SlotMachine != nullptr;
}

/**
 * Checks if the given player is the active player.
 * @param PlayerIndex The index of the player to check
 * @return True if the player is the active player
 */
bool ATurnManager::IsActivePlayer(int32 PlayerIndex) const {
	return PlayerIndex >= 0
		&& PlayerIndex < PlayerCount
		&& PlayerIndex == ActivePlayerIndex;
}

/**
 * Checks for the normal match end: every player has finished their turn in the final round.
 * @return True if the last round is complete
 */
bool ATurnManager::HasReachedRoundLimit() const
{
	// EndTurn moves ActivePlayerIndex past the last player when a round is complete.
	const bool bRoundComplete = ActivePlayerIndex >= PlayerCount;
	return bRoundComplete && RoundNumber >= MaxRounds;
}

/**
 * Removes a player from the match. Ends the game if only one player is left.
 * @param PlayerIndex The player to eliminate
 * @return True if the player was eliminated
 */
bool ATurnManager::EliminatePlayer(int32 PlayerIndex)
{
	// Only eliminate players while the match is running
	if (CurrentPhase == ETurnPhase::NotStarted || isGameOver())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Elimination rejected: The match is not running.")
		);

		return false;
	}

	// Check if the player exists and is still in the match
	if (PlayerIndex < 0 || PlayerIndex >= PlayerCount || IsPlayerEliminated(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Elimination rejected: Player %d is not in the match."),
			PlayerIndex + 1
		);

		return false;
	}

	EliminatedPlayers.Add(PlayerIndex);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d was eliminated. %d players remain."),
		PlayerIndex + 1,
		GetRemainingPlayerCount()
	);

	// Last player standing wins straight away, even in the middle of a turn.
	if (GetRemainingPlayerCount() <= 1)
	{
		const int32 Winner = GetLastPlayerStanding();
		if (Winner != INDEX_NONE)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d is the last player standing."),
				Winner + 1
			);
		}

		EndGame();
		return true;
	}

	// An eliminated player can't finish their turn, so pass it on.
	if (PlayerIndex == ActivePlayerIndex)
	{
		EndTurn();
	}

	return true;
}

/**
 * @return The only player left in the match, or INDEX_NONE (-1) while more than one player remains.
 */
int32 ATurnManager::GetLastPlayerStanding() const
{
	if (GetRemainingPlayerCount() != 1)
	{
		return INDEX_NONE;
	}

	for (int32 PlayerIndex = 0; PlayerIndex < PlayerCount; PlayerIndex++)
	{
		if (!IsPlayerEliminated(PlayerIndex))
		{
			return PlayerIndex;
		}
	}

	return INDEX_NONE;
}

/**
 * Sets the current phase of the turn.
 * @param NewPhase The new phase to set
 */
void ATurnManager::SetPhase(ETurnPhase NewPhase)
{
	if (CurrentPhase == NewPhase)
	{
		return;
	}

	CurrentPhase = NewPhase;
	OnPhaseChanged.Broadcast(NewPhase);
}

/**
 * Starts a new turn for the active player, 
 * setting the phase to item choice and notifying listeners.
 */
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

/**
 * Uses an item for the specified player.
 * @param PlayerIndex The index of the player using the item
 * @return True if the item was used successfully
 */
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

	//TODO: Actually use the item here. For now, we just wait for OnItemUseFinished to be called.
	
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

/**
 * Called when the item use is finished, transitioning to the ready-for-slot phase.
 */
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

/**
 * Skips the item use for the specified player.
 * @param PlayerIndex The index of the player skipping the item use
 * @return True if the skip was successful
 */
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

/**
 * Activates the slot amchine for the active player
 * 
 * @param PlayerIndex The index of the player activating the slot machine
 * @return True if the slot machine was activated successfully
 */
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

/**
 * Called when the slot machine returns a result.
 * @param Steps The number of steps the player will move.
 */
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

/**
 * Handles the choice of a move amount.
 * @param MoveAmount The number of steps the player will move.
 */
void ATurnManager::HandleMoveChosen(int32 MoveAmount)
{
	OnSlotResult(MoveAmount);
}

/**
 * Called by the movement system when the player has finished moving.
 */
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
	
	//TODO: Notify the tile system to resolve the landing tile effect. It should call OnTileResolved() when done.
}

/**
 * Called when the landing tile's effect is done. Ends the turn.
 */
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

/**
 * Ends the current turn and starts the next player's turn, or ends the round after the last player.
 * Eliminated players are skipped.
 */
void ATurnManager::EndTurn()
{
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d ended their turn."),
		ActivePlayerIndex + 1
	);

	// Move on to the next player who is still in the match.
	do
	{
		ActivePlayerIndex++;
	}
	while (ActivePlayerIndex < PlayerCount && IsPlayerEliminated(ActivePlayerIndex));

	// Every player has had their turn this round.
	if (ActivePlayerIndex >= PlayerCount)
	{
		EndRound();
		return;
	}

	PendingMovementSteps = 0;
	StartTurn();
}

/**
 * Called when every player has finished their turn this round.
 * Starts the end-of-round minigame if there is a MinigameManager, otherwise goes straight on to the next round.
 */
void ATurnManager::EndRound()
{
	PendingMovementSteps = 0;

	if (MinigameManager && MinigameManager->StartRandomMinigame())
	{
		SetPhase(ETurnPhase::PlayingMinigame);

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Round %d is over. Starting the end-of-round minigame."),
			RoundNumber
		);

		return;
	}

	StartNextRound();
}

/**
 * Starts the next round with the first player still in the match, or ends the game if the last round is over.
 */
void ATurnManager::StartNextRound()
{
	if (HasReachedRoundLimit())
	{
		EndGame();
		return;
	}

	RoundNumber++;
	ActivePlayerIndex = 0;

	// At least one player is left, otherwise the game would already be over.
	while (IsPlayerEliminated(ActivePlayerIndex))
	{
		ActivePlayerIndex++;
	}

	PendingMovementSteps = 0;
	StartTurn();
}

/**
 * Called when the end-of-round minigame is over and the players are back on the board.
 * Starts the next round, or ends the game if that was the last round.
 */
void ATurnManager::HandleMinigameEnded()
{
	// The game may have ended during the minigame, for example if all but one player was eliminated.
	if (CurrentPhase != ETurnPhase::PlayingMinigame)
	{
		return;
	}

	StartNextRound();
}

/**
 * Ends the game, setting the phase to GameOver and notifying listeners.
 */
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
