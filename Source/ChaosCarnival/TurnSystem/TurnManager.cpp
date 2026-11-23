#include "TurnManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Minigames/MinigameManager.h"
#include "Player/Health/HealthComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerStatus/PlayerStatusComponent.h"
#include "TurnSystem/SlotChoiceTypes.h"
#include "TurnSystem/BoardPathTypes.h"
#include "Core/ChaosCarnivalGameModeBase.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Items/ItemDefinition.h"
#include "Items/ItemUseComponent.h"
#include "Items/WeaponItemDefinition.h"
#include "Items/TrapItemDefinition.h"
#include "Items/UtilityItemDefinition.h"
#include "Player/Health/DamageInfo.h"
#include "Kismet/GameplayStatics.h"
#include "ShopTransactionComponent.h"

/**
 * Sets up the turn manager and initializes the first turn.
 */
ATurnManager::ATurnManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

/**
 * Connects the slot machine and the minigame manager, and registers players already in the world.
 * The first turn starts once every player is registered.
 */
void ATurnManager::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_Client)
	{
		return;
	}

	ApplyRequestedPlayerCount();

	// Clients see the board's starting state (not started, round 1) before the first turn.
	PushTurnStateToGameState();

	// End the turn or the round once the players are back from a minigame.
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
			SlotMachine->OnSpinFinished.AddDynamic(this, &ATurnManager::HandleSpinFinished);
			if (bUseUmgSlotChoice)
			{
				// The active player chooses in their own Slot Choice panel. The built-in prompt would open on the server's screen.
				SlotMachine->SetShowChoicePrompt(false);
			}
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

	// Initial players can be spawned before the level actors receive BeginPlay.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		RegisterPlayer(It->Get());
	}
}

/**
 * @return True if a slot machine was found on SlotMachineActor in beginPlay.
 */
bool ATurnManager::HasSlotMachine() const
{
	return SlotMachine != nullptr;
}

/**
 * Replaces PlayerCount with the count chosen in the player selection menu or on the command line.
 * Keeps the value set in the level when no count was given.
 */
void ATurnManager::ApplyRequestedPlayerCount()
{
	const AChaosCarnivalGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AChaosCarnivalGameModeBase>();
	if (!GameMode)
	{
		return;
	}

	const int32 Requested = GameMode->GetRequestedPlayerCount();
	if (Requested == INDEX_NONE)
	{
		return;
	}

	PlayerCount = FMath::Clamp(Requested, 1, MaxPlayerCount);
	if (PlayerCount != Requested)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurnManager: requested player count %d is out of range, using %d."), Requested, PlayerCount);
	}

	UE_LOG(LogTemp, Log, TEXT("TurnManager: playing with %d players."), PlayerCount);
}

void ATurnManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(BoardMovementTimer);
	bSlotChoicePending = false;
	SlotChoicePlayer.Reset();
	Super::EndPlay(EndPlayReason);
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
	UpdatePlayerStatuses();

	// Mark the engine PlayerState as a spectator. Camera/input behavior is left
	// to the game's eventual spectator design.
	if (AChaosCarnivalPlayerState* PlayerState = GetBoardPlayerState(PlayerIndex))
	{
		PlayerState->SetIsSpectator(true);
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

	// An eliminated player can't finish their turn, so pass it on. During a minigame the turn is passed on
	// when the players are back on the board (HandleMinigameEnded), not while they are still playing.
	if (PlayerIndex == ActivePlayerIndex && CurrentPhase != ETurnPhase::PlayingMinigame)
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
 * @param PlayerIndex The player's turn index
 * @return The player's PlayerState, or null if no player has registered with this index
 */
AChaosCarnivalPlayerState* ATurnManager::GetBoardPlayerState(int32 PlayerIndex) const
{
	const APlayerController* PlayerController = RegisteredPlayers.IsValidIndex(PlayerIndex)
		? RegisteredPlayers[PlayerIndex].Get()
		: nullptr;

	return IsValid(PlayerController) ? PlayerController->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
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

void ATurnManager::AssignCharacter(AChaosCarnivalPlayerState* PlayerState) const
{
	const int32 CharacterCount = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters.Num();
	if (!PlayerState || CharacterCount == 0)
	{
		return;
	}

	TArray<int32> Taken;
	for (const APlayerController* Other : RegisteredPlayers)
	{
		const AChaosCarnivalPlayerState* OtherState =
			IsValid(Other) ? Other->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
		if (OtherState && OtherState != PlayerState)
		{
			Taken.Add(OtherState->GetCharacterIndex());
		}
	}

	const int32 Current = PlayerState->GetCharacterIndex();
	if (Current >= 0 && Current < CharacterCount && !Taken.Contains(Current))
	{
		return;
	}

	TArray<int32> Free;
	for (int32 Character = 0; Character < CharacterCount; ++Character)
	{
		if (!Taken.Contains(Character))
		{
			Free.Add(Character);
		}
	}
	PlayerState->SetCharacterIndex(Free.Num() > 0
		? Free[FMath::RandHelper(Free.Num())]
		: FMath::RandHelper(CharacterCount));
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

	// RegisterPlayer gives every player their turn index.
	const AChaosCarnivalPlayerState* PlayerState = Cast<AChaosCarnivalPlayerState>(DeadActor);
	const int32 PlayerIndex = PlayerState ? PlayerState->BoardPlayerIndex : INDEX_NONE;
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
	UpdatePlayerStatuses();
	PushTurnStateToGameState();
	OnPhaseChanged.Broadcast(NewPhase);
}

/**
 * True while a player is taking their turn.
 * Nobody is "active" before the first turn, during the minigame, or after the game ends.
 */
bool ATurnManager::IsTurnRunning() const
{
	return CurrentPhase != ETurnPhase::NotStarted
		&& CurrentPhase != ETurnPhase::PlayingMinigame
		&& CurrentPhase != ETurnPhase::GameOver;
}

/**
 * Copies the phase, the active player and the round to the ChaosCarnivalGameState, which replicates them
 * to every client. The active player is INDEX_NONE while no turn is running.
 * Does nothing without a ChaosCarnivalGameState (e.g. automation tests with a plain game state).
 *
 * SetPhase and StartTurn call this. Every other change of ActivePlayerIndex or RoundNumber (EndTurn,
 * EndRound, StartNextRound, EndGame, RegisterPlayer) is followed by one of them, so the clients
 * get the new player, round and phase in one update instead of a half-finished state in between.
 */
void ATurnManager::PushTurnStateToGameState()
{
	if (!HasAuthority())
	{
		return;
	}

	const UWorld* World = GetWorld();
	AChaosCarnivalGameState* ChaosGameState = World ? World->GetGameState<AChaosCarnivalGameState>() : nullptr;
	if (!ChaosGameState)
	{
		return;
	}

	// After the last turn of a round ActivePlayerIndex is PlayerCount, which is not a player.
	const bool bHasActivePlayer = IsTurnRunning() && ActivePlayerIndex >= 0 && ActivePlayerIndex < PlayerCount;
	ChaosGameState->SetTurnState(CurrentPhase, bHasActivePlayer ? ActivePlayerIndex : INDEX_NONE, RoundNumber);
}

/**
 * Writes each registered player's turn index and active-turn flag to their PlayerState.
 * The PlayerStatusComponent replicates, so every client (and the HUD) can see whose turn it is.
 */
void ATurnManager::UpdatePlayerStatuses()
{
	if (!HasAuthority()) return;

	const bool bTurnRunning = IsTurnRunning();

	for (int32 Index = 0; Index < RegisteredPlayers.Num(); ++Index)
	{
		AChaosCarnivalPlayerState* PS = GetBoardPlayerState(Index);
		UPlayerStatusComponent* Status = PS ? PS->GetPlayerStatusComponent() : nullptr;
		if (!Status) continue;

		Status->SetTurnIndex(Index);
		Status->SetActiveTurn(bTurnRunning && Index == ActivePlayerIndex && !IsPlayerEliminated(Index));
	}
}

/**
 * Starts a new turn for the active player, 
 * setting the phase to item choice and notifying listeners.
 */
void ATurnManager::StartTurn() 
{
	// Rocket Skates and Rigged Reel only last for the turn they were used in.
	TurnBonusSteps = 0;
	TurnExtraSpins = 0;

	// Set the current phase to item choice
	SetPhase(ETurnPhase::ItemChoice);
	UpdatePlayerStatuses();
	// SetPhase does nothing when the phase is already ItemChoice (the active player was eliminated
	// during item choice), but the active player and round may still have changed.
	PushTurnStateToGameState();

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
	if (GetNetMode() == NM_Client) return false;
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
 * Uses one of the active player's items on a target the server checks, then moves on to the slot machine.
 */
bool ATurnManager::UseInventoryItem(int32 PlayerIndex, UItemDefinition* Item, AActor* Target)
{
	if (GetNetMode() == NM_Client) return false;
	if (!IsActivePlayer(PlayerIndex) || CurrentPhase != ETurnPhase::ItemChoice || !IsValid(Item))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Item use rejected: Player %d is not active, it is not the item-choice phase, or there is no item."),
			PlayerIndex + 1
		);

		return false;
	}

	APlayerController* PC = RegisteredPlayers.IsValidIndex(PlayerIndex) ? RegisteredPlayers[PlayerIndex].Get() : nullptr;
	UItemUseComponent* ItemUse = IsValid(PC) ? PC->FindComponentByClass<UItemUseComponent>() : nullptr;
	if (!ItemUse)
	{
		UE_LOG(LogTemp, Error, TEXT("Item use rejected: Player %d's controller has no ItemUseComponent."), PlayerIndex + 1);
		return false;
	}

	// The server picks the target, so a client can't put a trap somewhere else or attack itself.
	AActor* ItemTarget = nullptr;
	if (Item->Type == EItemType::Weapon)
	{
		int32 TargetIndex = INDEX_NONE;
		for (int32 Index = 0; Index < RegisteredPlayers.Num(); ++Index)
		{
			if (IsValid(Target) && GetBoardPlayerState(Index) == Target)
			{
				TargetIndex = Index;
				break;
			}
		}
		if (TargetIndex == INDEX_NONE || TargetIndex == PlayerIndex || IsPlayerEliminated(TargetIndex))
		{
			UE_LOG(LogTemp, Warning, TEXT("Item use rejected: a weapon needs a rival who is still in the match."));
			return false;
		}
		ItemTarget = Target;
	}
	else if (Item->Type == EItemType::Trap)
	{
		// Traps go on the tile the user is standing on.
		const AChaosCarnivalPlayerState* PS = GetBoardPlayerState(PlayerIndex);
		ItemTarget = PS ? PS->CurrentTile.Get() : nullptr;
		if (!IsValid(ItemTarget))
		{
			UE_LOG(LogTemp, Warning, TEXT("Item use rejected: Player %d is not on a tile to put the trap on."), PlayerIndex + 1);
			return false;
		}
		if (HasTrap(ItemTarget))
		{
			UE_LOG(LogTemp, Warning, TEXT("Item use rejected: there is already a trap on %s."), *ItemTarget->GetName());
			return false;
		}
	}

	// Removes the item and fires OnItemUsed. Rejects items the player doesn't have.
	if (!ItemUse->UseItem(Item, ItemTarget))
	{
		UE_LOG(LogTemp, Warning, TEXT("Item use rejected: Player %d can't use %s."), PlayerIndex + 1, *Item->Name.ToString());
		return false;
	}

	SetPhase(ETurnPhase::UsingItem);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d used %s on %s."),
		PlayerIndex + 1,
		*Item->Name.ToString(),
		ItemTarget ? *ItemTarget->GetName() : TEXT("themselves")
	);

	ApplyItemEffect(PlayerIndex, Item, ItemTarget);

	// A hit can knock out the last rival and end the match, so only move on if the turn is still here.
	if (CurrentPhase == ETurnPhase::UsingItem)
	{
		OnItemUseFinished();
	}
	return true;
}

/**
 * Called when the item use is finished, transitioning to the ready-for-slot phase.
 */
void ATurnManager::OnItemUseFinished()
{
	if (GetNetMode() == NM_Client) return;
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
	if (GetNetMode() == NM_Client) return false;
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
 * Called by the movement system when the player has finished moving.
 */
void ATurnManager::OnMovementFinished()
{
	if (GetNetMode() == NM_Client) return;
	if (PendingMovementSteps > 0) return;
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
	
	// A minigame tile starts a minigame for every player. The turn ends when they are back on the board.
	const AChaosCarnivalPlayerState* PS = GetBoardPlayerState(ActivePlayerIndex);
	const AActor* LandingTile = PS ? PS->CurrentTile.Get() : nullptr;

	// A rival's trap goes off first. It can knock the player out, which ends their turn.
	TriggerTrap(ActivePlayerIndex, PS ? PS->CurrentTile.Get() : nullptr);
	if (CurrentPhase != ETurnPhase::ResolvingTile)
	{
		return;
	}
	if (IsValid(LandingTile) && LandingTile->ActorHasTag(MinigameTileTag))
	{
		if (MinigameManager && MinigameManager->StartRandomMinigame())
		{
			bPlayingTileMinigame = true;
			SetPhase(ETurnPhase::PlayingMinigame);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on minigame tile %s. Starting a minigame."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName()
			);

			return;
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Player %d landed on minigame tile %s, but no minigame could start."),
			ActivePlayerIndex + 1,
			*LandingTile->GetName()
		);
	}

	// Blue tiles give tickets, red tiles take them.
	UTicketComponent* Tickets = PS ? PS->GetTicketComponent() : nullptr;
	if (IsValid(LandingTile) && Tickets)
	{
		if (LandingTile->ActorHasTag(BlueTileTag))
		{
			Tickets->AddTickets(TileTicketAmount);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on blue tile %s and got %d tickets."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName(),
				TileTicketAmount
			);
		}
		else if (LandingTile->ActorHasTag(RedTileTag))
		{
			// SpendTickets refuses when there aren't enough, so take what the player has.
			const int32 Taken = FMath::Min(TileTicketAmount, Tickets->GetTickets());
			Tickets->SpendTickets(Taken);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on red tile %s and lost %d tickets."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName(),
				Taken
			);
		}
	}

	// Shop tiles open the shop on the player's own machine. The turn waits here until they press End turn.
	if (IsValid(LandingTile) && LandingTile->ActorHasTag(ShopTileTag))
	{
		APlayerController* PC = RegisteredPlayers.IsValidIndex(ActivePlayerIndex) ? RegisteredPlayers[ActivePlayerIndex].Get() : nullptr;
		UShopTransactionComponent* Shop = IsValid(PC) ? PC->FindComponentByClass<UShopTransactionComponent>() : nullptr;
		if (Shop)
		{
			Shop->ClientOpenShop();

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on shop tile %s. Opening the shop."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName()
			);
		}
		else
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Player %d landed on shop tile %s, but their controller has no ShopTransactionComponent."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName()
			);
		}
	}

	//TODO: Notify the tile system to resolve other landing tile effects. It should call OnTileResolved() when done.
}

/**
 * Called when the landing tile's effect is done. Ends the turn.
 */
void ATurnManager::OnTileResolved()
{
	if (GetNetMode() == NM_Client) return;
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

	// The turn can end mid-move or mid-spin, for example when the active player is eliminated.
	CancelBoardMovement();
	CancelSlotChoice();

	// Move on to the next player who is still in the match and doesn't have to skip this turn.
	do
	{
		ActivePlayerIndex++;
	}
	while (ActivePlayerIndex < PlayerCount
		&& (IsPlayerEliminated(ActivePlayerIndex) || ConsumeSkippedTurn(ActivePlayerIndex)));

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
		bPlayingTileMinigame = false;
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

	// The first player who is still in the match and doesn't have to skip this turn.
	while (ActivePlayerIndex < PlayerCount
		&& (IsPlayerEliminated(ActivePlayerIndex) || ConsumeSkippedTurn(ActivePlayerIndex)))
	{
		ActivePlayerIndex++;
	}

	// Everyone left had to skip, so the whole round is skipped.
	if (ActivePlayerIndex >= PlayerCount)
	{
		EndRound();
		return;
	}

	PendingMovementSteps = 0;
	StartTurn();
}

/**
 * Called when a minigame is over and the players are back on the board.
 * After a minigame tile's minigame, ends the turn of the player who landed on the tile.
 * After the end-of-round minigame, starts the next round, or ends the game if that was the last round.
 */
void ATurnManager::HandleMinigameEnded()
{
	// The game may have ended during the minigame, for example if all but one player was eliminated.
	if (CurrentPhase != ETurnPhase::PlayingMinigame)
	{
		return;
	}

	if (bPlayingTileMinigame)
	{
		bPlayingTileMinigame = false;
		EndTurn();
		return;
	}

	StartNextRound();
}

/**
 * Ends the game, setting the phase to GameOver and notifying listeners.
 */
void ATurnManager::EndGame()
{
	CancelBoardMovement();
	CancelSlotChoice();
	SetPhase(ETurnPhase::GameOver);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Game over after %d rounds."),
		RoundNumber
	);

	OnGameOver.Broadcast();
}




void ATurnManager::RegisterPlayer(APlayerController* NewPlayer)
{
	// BeginPlay registers initial controllers after the slot machine is connected.
	if (!HasActorBegunPlay()) return;

	if (GetNetMode() == NM_Client || !HasAuthority() || !IsValid(NewPlayer) ||
		!IsValid(StartTile))
	{
		if (GetNetMode() != NM_Client && !IsValid(StartTile))
		{
			UE_LOG(LogTemp, Error, TEXT("TurnManager: assign Board > Start Tile before registering players."));
		}
		return;
	}

	if (RegisteredPlayers.Contains(NewPlayer) ||
		RegisteredPlayers.Num() >= GetPlayerCount())
	{
		return;
	}

	AChaosCarnivalPlayerState* PS =
		NewPlayer->GetPlayerState<AChaosCarnivalPlayerState>();

	if (!PS || !IsValid(NewPlayer->GetPawn()))
	{
		UE_LOG(LogTemp, Warning, TEXT("TurnManager: %s needs a ChaosCarnivalPlayerState and a spawned pawn."), *NewPlayer->GetName());
		return;
	}

	const int32 Index = RegisteredPlayers.Num();

	if (APawn* Pawn = NewPlayer->GetPawn())
	{
		const FVector Offset(
			(Index % 2 == 0 ? -50.0f : 50.0f),
			(Index < 2 ? -50.0f : 50.0f),
			PawnHeightOffset
		);

		Pawn->SetReplicates(true);
		// Keep board pawns on every machine while players are away in a minigame level, far from the board.
		// Otherwise clients drop and recreate them, which resets their board camera to the pawn's current facing.
		Pawn->bAlwaysRelevant = true;
		// The board component replicates a timed route instead of CharacterMovement snapshots.
		Pawn->SetReplicateMovement(false);
		if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
		{
			// Board positions are controlled by the server, including height above each tile.
			Movement->DisableMovement();
		}
		if (!Pawn->SetActorLocation(
			StartTile->GetActorLocation() + Offset,
			false,
			nullptr,
			ETeleportType::TeleportPhysics
		))
		{
			UE_LOG(LogTemp, Error, TEXT("TurnManager: could not place %s on StartTile."), *Pawn->GetName());
			return;
		}
		UBoardPawnMovementComponent* BoardMovement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
		if (!BoardMovement)
		{
			BoardMovement = NewObject<UBoardPawnMovementComponent>(Pawn);
			BoardMovement->RegisterComponent();
		}
		BoardMovement->StopTravel(false);
	}

	RegisteredPlayers.Add(NewPlayer);
	PS->BoardPlayerIndex = Index;
	PS->CurrentTile = StartTile;
	AssignCharacter(PS);
	RegisterPlayerState(PS);
	UpdatePlayerStatuses();

	UE_LOG(LogTemp, Log, TEXT("Registered board player %d as %s"), Index + 1, *PS->GetCharacterName().ToString());

	if (RegisteredPlayers.Num() == GetPlayerCount() &&
		GetCurrentPhase() == ETurnPhase::NotStarted)
	{
		StartTurn();
	}
}
