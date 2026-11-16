#include "TurnManager.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Minigames/MinigameManager.h"
#include "Player/Health/HealthComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerStatus/PlayerStatusComponent.h"
#include "TurnSystem/SlotChoiceTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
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
	UpdateTurnCamera();
	OnPhaseChanged.Broadcast(NewPhase);
}

void ATurnManager::UpdateTurnCamera()
{
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	// One target for everyone, or null to use the active player's pawn (with each controller's own pawn as fallback).
	AActor* SharedViewTarget = nullptr;
	switch (CurrentPhase)
	{
	case ETurnPhase::WaitingForSlotResult:
		if (!IsValid(SlotMachineCamera))
		{
			if (!bWarnedMissingSlotMachineCamera)
			{
				bWarnedMissingSlotMachineCamera = true;
				const FString Warning = FString::Printf(
					TEXT("TurnManager %s: Slot Machine Camera is not set, so the cameras do not switch to the slot machine. ")
					TEXT("Set Turn | Camera > Slot Machine Camera on the TurnManager in the level."), *GetName());
				UE_LOG(LogTemp, Warning, TEXT("%s"), *Warning);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Orange, Warning);
				}
			}
			// Skip only this switch: everyone keeps watching the active player.
			return;
		}
		SharedViewTarget = SlotMachineCamera.Get();
		break;

	case ETurnPhase::ItemChoice:
	case ETurnPhase::UsingItem:
	case ETurnPhase::ReadyForSlot:
	case ETurnPhase::Moving:
	case ETurnPhase::ResolvingTile:
		SharedViewTarget = GetActivePlayerPawn();
		break;

	default:
		// NotStarted, PlayingMinigame, GameOver: the minigame and the results screen own the cameras.
		return;
	}

	// Every controller: board players, eliminated players and spectators.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PlayerController = It->Get();
		if (!IsValid(PlayerController))
		{
			continue;
		}

		// A pawn, never a PlayerState: clients cannot resolve other players' PlayerStates to a pawn.
		AActor* NewViewTarget = SharedViewTarget;
		if (!NewViewTarget)
		{
			NewViewTarget = PlayerController->GetPawn() ? static_cast<AActor*>(PlayerController->GetPawn()) : PlayerController;
		}

		// Already looking at (or blending to) it: calling again could restart or cut the blend.
		if (PlayerController->GetViewTarget() == NewViewTarget)
		{
			continue;
		}

		PlayerController->SetViewTargetWithBlend(NewViewTarget, CameraBlendTime, CameraBlendFunction);
	}
}

APawn* ATurnManager::GetActivePlayerPawn() const
{
	const APlayerController* ActiveController = RegisteredPlayers.IsValidIndex(ActivePlayerIndex)
		? RegisteredPlayers[ActivePlayerIndex].Get()
		: nullptr;
	APawn* ActivePawn = IsValid(ActiveController) ? ActiveController->GetPawn() : nullptr;
	return IsValid(ActivePawn) ? ActivePawn : nullptr;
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
	// Set the current phase to item choice
	SetPhase(ETurnPhase::ItemChoice);
	UpdatePlayerStatuses();
	// SetPhase does nothing when the phase is already ItemChoice (the active player was eliminated
	// during item choice), but the active player and round may still have changed.
	PushTurnStateToGameState();
	UpdateTurnCamera();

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
 * Activates the slot amchine for the active player
 * 
 * @param PlayerIndex The index of the player activating the slot machine
 * @return True if the slot machine was activated successfully
 */
bool ATurnManager::ActivateSlot(int32 PlayerIndex)
{
	if (GetNetMode() == NM_Client) return false;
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
	if (GetNetMode() == NM_Client) return;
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
	
	// Listeners observe the request; C++ movement owns completion.
	OnMoveRequested.Broadcast(ActivePlayerIndex, Steps);
	if (!MoveActivePlayerAlongBoard(Steps))
	{
		UE_LOG(LogTemp, Error, TEXT("Board movement failed for player %d; check its pawn and CurrentTile."), ActivePlayerIndex + 1);
		PendingMovementSteps = 0;
		SetPhase(ETurnPhase::ReadyForSlot);
	}
}

/**
 * Handles the choice of a move amount.
 * @param MoveAmount The number of steps the player will move.
 */
void ATurnManager::HandleMoveChosen(int32 MoveAmount)
{
	// Whoever chose (the player's panel, the key tester or the built-in prompt), the offer is over.
	ClearSlotChoiceOffer();
	if (bUseUmgSlotChoice && SlotMachine)
	{
		// Undo the built-in prompt HandleSpinFinished may have turned on for one spin.
		SlotMachine->SetShowChoicePrompt(false);
	}

	if (bDiscardingSlotChoice)
	{
		return;
	}
	OnSlotResult(MoveAmount);
}

/**
 * Called when the slot machine's reels stop. Offers the rolled values to the active player's own UI.
 * @param Values The move amount of each reel, left to right.
 */
void ATurnManager::HandleSpinFinished(const TArray<int32>& Values)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || !SlotMachine)
	{
		return;
	}

	// The turn that spun ended while the reels were turning (e.g. the player was eliminated), so nobody may choose.
	if (CurrentPhase != ETurnPhase::WaitingForSlotResult)
	{
		CancelSlotChoice();
		return;
	}

	if (!bUseUmgSlotChoice)
	{
		return;
	}

	APlayerController* PC = RegisteredPlayers.IsValidIndex(ActivePlayerIndex) ? RegisteredPlayers[ActivePlayerIndex].Get() : nullptr;
	AChaosCarnivalPlayerController* BoardPC = Cast<AChaosCarnivalPlayerController>(PC);
	if (!BoardPC)
	{
		// Without our controller there is no panel to offer to. The slot machine opens its prompt right after this.
		UE_LOG(LogTemp, Error,
			TEXT("TurnManager: player %d has no ChaosCarnivalPlayerController; using the slot machine's built-in prompt on the server for this spin."),
			ActivePlayerIndex + 1);
		SlotMachine->SetShowChoicePrompt(true);
		return;
	}

	const TArray<FSlotChoiceOption> Options = FSlotChoiceOptions::MakeOptions(SlotMachine->GetRolledSymbols(), Values);
	bSlotChoicePending = true;
	SlotChoicePlayer = BoardPC;
	BoardPC->ClientOfferSlotChoices(Options, ++SlotChoiceRequestId);

	UE_LOG(LogTemp, Log, TEXT("Board player %d choosing between %d slot values."), ActivePlayerIndex + 1, Options.Num());
}

/**
 * Server: the active player's answer to ClientOfferSlotChoices.
 * @return True if the value was accepted and the move started
 */
bool ATurnManager::ChooseSlotValue(APlayerController* RequestingPlayer, int32 ReelIndex, int32 RequestId)
{
	const TCHAR* RejectReason = nullptr;
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		RejectReason = TEXT("not the server");
	}
	else if (CurrentPhase != ETurnPhase::WaitingForSlotResult)
	{
		RejectReason = TEXT("not waiting for a slot result");
	}
	else if (!RequestingPlayer || !RegisteredPlayers.IsValidIndex(ActivePlayerIndex)
		|| RegisteredPlayers[ActivePlayerIndex] != RequestingPlayer)
	{
		RejectReason = TEXT("not the active player");
	}
	else if (!bSlotChoicePending || RequestId != SlotChoiceRequestId)
	{
		RejectReason = TEXT("no open offer with this request id");
	}
	else if (!SlotMachine || !SlotMachine->IsAwaitingChoice())
	{
		RejectReason = TEXT("the slot machine is not waiting for a choice");
	}
	else if (!SlotMachine->GetRolledSymbols().IsValidIndex(ReelIndex))
	{
		RejectReason = TEXT("no such reel");
	}

	if (RejectReason)
	{
		UE_LOG(LogTemp, Verbose, TEXT("Slot value choice from %s rejected (reel %d, request %d): %s."),
			*GetNameSafe(RequestingPlayer), ReelIndex, RequestId, RejectReason);
		return false;
	}

	// Close the player's panel, then move: ChooseMove fires OnMoveChosen -> HandleMoveChosen -> OnSlotResult.
	ClearSlotChoiceOffer();
	return SlotMachine->ChooseMove(ReelIndex);
}

void ATurnManager::ClearSlotChoiceOffer()
{
	if (!bSlotChoicePending)
	{
		return;
	}

	bSlotChoicePending = false;
	if (AChaosCarnivalPlayerController* BoardPC = SlotChoicePlayer.Get())
	{
		BoardPC->ClientClearSlotChoices();
	}
	SlotChoicePlayer.Reset();
}

void ATurnManager::CancelSlotChoice()
{
	ClearSlotChoiceOffer();

	if (!SlotMachine)
	{
		return;
	}

	// Nobody will choose any more. Without this the machine keeps waiting and the next player's spin fails.
	// A spin that is still running is freed in HandleSpinFinished when its reels stop.
	if (SlotMachine->IsAwaitingChoice())
	{
		TGuardValue<bool> DiscardGuard(bDiscardingSlotChoice, true);
		SlotMachine->ChooseMove(0);
	}

	if (bUseUmgSlotChoice)
	{
		SlotMachine->SetShowChoicePrompt(false);
	}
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

	// At least one player is left, otherwise the game would already be over.
	while (IsPlayerEliminated(ActivePlayerIndex))
	{
		ActivePlayerIndex++;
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
		Pawn->SetReplicateMovement(true);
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
	}

	RegisteredPlayers.Add(NewPlayer);
	PS->BoardPlayerIndex = Index;
	PS->CurrentTile = StartTile;
	RegisterPlayerState(PS);
	UpdatePlayerStatuses();

	UE_LOG(LogTemp, Log, TEXT("Registered board player %d"), Index + 1);

	if (RegisteredPlayers.Num() == GetPlayerCount() &&
		GetCurrentPhase() == ETurnPhase::NotStarted)
	{
		StartTurn();
	}
}


static TArray<AActor*> GetNextBoardTiles(AActor* Tile)
{
	TArray<AActor*> Choices;
	if (!IsValid(Tile))
	{
		return Choices;
	}

	const FObjectPropertyBase* Property =
		FindFProperty<FObjectPropertyBase>(
			Tile->GetClass(),
			TEXT("NextTile")
		);

	if (Property)
	{
		if (AActor* Next = Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Tile)); IsValid(Next))
		{
			Choices.Add(Next);
		}
		return Choices;
	}

	const FArrayProperty* AdjacentSpaces = FindFProperty<FArrayProperty>(Tile->GetClass(), TEXT("NextTile"));
	if (!AdjacentSpaces)
	{
		AdjacentSpaces = FindFProperty<FArrayProperty>(Tile->GetClass(), TEXT("AdjacentSpaces"));
	}
	const FObjectPropertyBase* TileProperty = AdjacentSpaces ? CastField<FObjectPropertyBase>(AdjacentSpaces->Inner) : nullptr;
	if (TileProperty)
	{
		FScriptArrayHelper Links(AdjacentSpaces, AdjacentSpaces->ContainerPtrToValuePtr<void>(Tile));
		for (int32 Index = 0; Index < Links.Num(); ++Index)
		{
			AActor* Next = Cast<AActor>(TileProperty->GetObjectPropertyValue(Links.GetRawPtr(Index)));
			if (IsValid(Next))
			{
				Choices.AddUnique(Next);
			}
		}
		return Choices;
	}

	UE_LOG(LogTemp, Warning, TEXT("Tile %s needs NextTile or an AdjacentSpaces actor array."), *Tile->GetName());
	return Choices;
}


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
	GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::TeleportToNextTile,
		FMath::Max(0.05f, TileStepInterval), true);
	return true;
}

void ATurnManager::TeleportToNextTile()
{
	if (GetNetMode() == NM_Client || CurrentPhase != ETurnPhase::Moving || PendingMovementSteps <= 0)
	{
		GetWorldTimerManager().ClearTimer(BoardMovementTimer);
		return;
	}

	const int32 Index = GetActivePlayerIndex();
	APlayerController* PC = RegisteredPlayers.IsValidIndex(Index) ? RegisteredPlayers[Index].Get() : nullptr;
	APawn* Pawn = IsValid(PC) ? PC->GetPawn() : nullptr;
	AChaosCarnivalPlayerState* PS = IsValid(PC) ? PC->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
	const TArray<AActor*> Choices = IsValid(PS) ? GetNextBoardTiles(PS->CurrentTile) : TArray<AActor*>();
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

	const bool bMoved = Pawn->SetActorLocation(
		Destination->GetActorLocation() + Offset,
		false,
		nullptr,
		ETeleportType::TeleportPhysics
	);

	if (!bMoved)
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not move player %d onto %s."), Index + 1, *Destination->GetName());
		FinishBoardMovement();
		return;
	}

	PS->CurrentTile = Destination;
	Pawn->ForceNetUpdate();
	PS->ForceNetUpdate();
	--PendingMovementSteps;
	UE_LOG(LogTemp, Log, TEXT("Board player %d reached %s; %d steps remaining."), Index + 1, *Destination->GetName(), PendingMovementSteps);
	if (PendingMovementSteps == 0)
	{
		FinishBoardMovement();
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
	GetWorldTimerManager().SetTimer(BoardMovementTimer, this, &ATurnManager::TeleportToNextTile,
		FMath::Max(0.05f, TileStepInterval), true);
	return true;
}
