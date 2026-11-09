#include "TurnManager.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"

/**
 * Sets up the turn manager and initializes the first turn.
 */
ATurnManager::ATurnManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

/**
 * Connects the slot machine and starts the first turn
 */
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
	BindPlayerDeaths();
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
		&& PlayerIndex == ActivePlayerIndex
		&& !IsPlayerEliminated(PlayerIndex);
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
	if (!HasAuthority())
	{
		return false;
	}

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

	// Mark the engine PlayerState as a spectator. Camera/input behavior is left
	// to the game's eventual spectator design.
	if (const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr)
	{
		if (APlayerState* PlayerState = GameState->PlayerArray.IsValidIndex(PlayerIndex)
			? GameState->PlayerArray[PlayerIndex]
			: nullptr)
		{
			PlayerState->SetIsSpectator(true);
		}
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d was eliminated. %d players remain."),
		PlayerIndex + 1,
		GetRemainingPlayerCount()
	);

	OnPlayerEliminated.Broadcast(PlayerIndex);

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
 * Stops listening for players joining.
 */
void ATurnManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FGameModeEvents::GameModePostLoginEvent.Remove(PlayerJoinedHandle);
	Super::EndPlay(EndPlayReason);
}

/**
 * Listens for every player's death, including players who join later.
 * The player's position in GameState's PlayerArray is their turn index.
 */
void ATurnManager::BindPlayerDeaths()
{
	// Elimination is server-only, so clients have nothing to listen for.
	if (!HasAuthority())
	{
		return;
	}

	PlayerJoinedHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &ATurnManager::HandlePlayerJoined);

	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!GameState)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurnManager: no GameState, player deaths will not eliminate anyone."));
		return;
	}

	if (GameState->PlayerArray.Num() != PlayerCount)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("TurnManager: PlayerCount is %d but %d players are in the match. Missing players can never die."),
			PlayerCount,
			GameState->PlayerArray.Num()
		);
	}

	for (APlayerState* PlayerState : GameState->PlayerArray)
	{
		RegisterPlayerState(Cast<AChaosCarnivalPlayerState>(PlayerState));
	}
}

/** Binds health death notifications for a player and handles an already-dead player. */
void ATurnManager::RegisterPlayerState(AChaosCarnivalPlayerState* PlayerState)
{
	UHealthComponent* Health = PlayerState ? PlayerState->GetHealthComponent() : nullptr;
	if (!Health)
	{
		return;
	}

	Health->OnDied.AddUniqueDynamic(this, &ATurnManager::HandlePlayerDied);
	if (Health->IsDead())
	{
		HandlePlayerDied(PlayerState);
	}
}

/**
 * Called when a player joins. The event is shared by every world, so ignore other worlds' players.
 */
void ATurnManager::HandlePlayerJoined(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (GameMode && NewPlayer && GameMode->GetWorld() == GetWorld())
	{
		RegisterPlayerState(NewPlayer->GetPlayerState<AChaosCarnivalPlayerState>());
	}
}

/**
 * Called when a player's health reaches zero. Removes them from the match.
 * @param DeadActor The PlayerState that owns the HealthComponent that died
 */
void ATurnManager::HandlePlayerDied(AActor* DeadActor)
{
	if (!HasAuthority())
	{
		return;
	}

	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!GameState)
	{
		return;
	}

	const int32 PlayerIndex = GameState->PlayerArray.IndexOfByKey(Cast<APlayerState>(DeadActor));
	if (PlayerIndex == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurnManager: %s died but is not a player in the match."), *GetNameSafe(DeadActor));
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("Player %d lost all health."), PlayerIndex + 1);
	EliminatePlayer(PlayerIndex);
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
	//TODO: Let the player choose which player to attack. Eliminated players (IsPlayerEliminated) can't be chosen.
	//TODO: Damage the chosen player with HealthComponent->ApplyDamage(). Set InstigatorPlayer to the attacker. Death and elimination are handled by HandlePlayerDied.
	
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
 * Ends the current turn and starts the next one, or ends the game if the last round is over.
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

		// After the last player, either end the game or start a new round.
		if (ActivePlayerIndex >= PlayerCount)
		{
			if (HasReachedRoundLimit())
			{
				EndGame();
				return;
			}

			ActivePlayerIndex = 0;
			RoundNumber++;
		}
	}
	while (IsPlayerEliminated(ActivePlayerIndex));

	PendingMovementSteps = 0;
	StartTurn();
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
