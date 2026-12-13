#include "TurnManager.h"
#include "Tiles/TileManager.h"
#include "Monsters/BoardMonsterManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Minigames/MinigameManager.h"
#include "Results/MatchWinnerLibrary.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Player/PlayerStatus/PlayerStatusComponent.h"
#include "Core/ChaosCarnivalGameModeBase.h"
#include "Core/ChaosCarnivalGameState.h"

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
	if (!IsValid(TileManager))
	{
		TActorIterator<ATileManager> Placed(GetWorld());
		if (Placed) TileManager = *Placed;
	}
	if (GetNetMode() == NM_Client)
	{
		return;
	}

	if (!IsValid(TileManager))
	{
		TileManager = GetWorld()->SpawnActor<ATileManager>();
		if (TileManager)
		{
			TileManager->BlueTileTag = BlueTileTag;
			TileManager->RedTileTag = RedTileTag;
			TileManager->ShopTileTag = ShopTileTag;
			TileManager->MinigameTileTag = MinigameTileTag;
			TileManager->TileTicketAmount = TileTicketAmount;
		}
	}

	if (!MonsterManager)
	{
		TActorIterator<ABoardMonsterManager> Placed(GetWorld());
		if (Placed) MonsterManager = *Placed;
	}
	if (MonsterManager) MonsterManager->Connect(this, TileManager);
	ApplyRequestedPlayerCount();
	ApplyRequestedRoundCount();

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

void ATurnManager::ApplyRequestedRoundCount()
{
	const AChaosCarnivalGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AChaosCarnivalGameModeBase>();
	const int32 Requested = GameMode ? GameMode->GetRequestedRoundCount() : INDEX_NONE;
	if (Requested == INDEX_NONE)
	{
		return;
	}

	// Any number of rounds is allowed, so "-Rounds=1" still tests the ending quickly.
	MaxRounds = FMath::Max(Requested, 1);
	if (MaxRounds != Requested)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurnManager: requested round count %d is out of range, using %d."), Requested, MaxRounds);
	}

	UE_LOG(LogTemp, Log, TEXT("TurnManager: playing %d rounds."), MaxRounds);
}

void ATurnManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority() && IsValid(MonsterManager)) MonsterManager->ResetMonsters(false);
	GetWorldTimerManager().ClearTimer(BoardMovementTimer);
	GetWorldTimerManager().ClearTimer(AutoEndTurnTimer);
	ShopWaitingFor.Reset();
	CancelItemAction();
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
 * Sets the current phase of the turn.
 * @param NewPhase The new phase to set
 */
void ATurnManager::SetPhase(ETurnPhase NewPhase)
{
	if (CurrentPhase == NewPhase)
	{
		return;
	}

	if (CurrentPhase == ETurnPhase::ChoosingSwapPlayer && SwapChooser.IsValid())
	{
		SwapChooser->ClientShowSwapPlayers({}, RoundNumber);
		SwapChooser.Reset();
	}
	if (CurrentPhase == ETurnPhase::MonsterActing && IsValid(MonsterManager)) MonsterManager->InterruptAction();
	// A shop only holds the turn while the landing is resolved. Once the turn moves on, a late close means nothing.
	if (NewPhase != ETurnPhase::ResolvingTile) ShopWaitingFor.Reset();
	CurrentPhase = NewPhase;
	UpdateAutoEndTurn();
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
 * Copies the phase, the active player, the round and the round count to the ChaosCarnivalGameState, which replicates them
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
	ChaosGameState->SetTurnState(CurrentPhase, bHasActivePlayer ? ActivePlayerIndex : INDEX_NONE, RoundNumber, MaxRounds);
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

	// The turn can end mid-move, mid-spin or mid-item, for example when the active player is eliminated.
	CancelBoardMovement();
	CancelSlotChoice();
	CancelItemAction();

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

	if (IsValid(MinigameManager) && IsValid(MonsterManager) &&
		MonsterManager->FinishBeforeMinigame(FSimpleDelegate::CreateUObject(this, &ThisClass::EndRound)))
		return;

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

	AChaosCarnivalPlayerState* UnopposedPlayer = nullptr;
	UMatchWinnerLibrary::GetMinigamePlayers(this, &UnopposedPlayer);
	if (UnopposedPlayer)
	{
		UnopposedPlayer->GetJokerCardComponent()->AddJokerCards(1);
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

	if (MonsterManager) MonsterManager->CompleteRound(RoundNumber);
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
		// No StartTurn will publish this round before the minigame selects its players.
		PushTurnStateToGameState();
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

	// A player may have disconnected while the board pawns were parked.
	for (int32 Index = 0; Index < RegisteredPlayers.Num(); ++Index)
	{
		if (const auto* State = GetBoardPlayerState(Index))
		{
			RefreshTilePositions(State->CurrentTile);
		}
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
	if (IsValid(MonsterManager)) MonsterManager->ResetMonsters(false);
	CancelBoardMovement();
	CancelSlotChoice();
	CancelItemAction();
	SetPhase(ETurnPhase::GameOver);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Game over after %d rounds."),
		RoundNumber
	);

	OnGameOver.Broadcast();
}
