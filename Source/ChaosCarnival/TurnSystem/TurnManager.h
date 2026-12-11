#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "TurnManager.generated.h"

class ATileManager;
class ABoardMonsterManager;
class USlotMachineMechanic;
class AChaosCarnivalPlayerController;
class AChaosCarnivalPlayerState;
class APlayerController;
class AMinigameManager;
class UItemDefinition;
struct FItemTestBoard;
struct FGameSound;
class UTrapItemDefinition;
class UUtilityItemDefinition;

// Phases a player can be in during their turn. 
// This is used to determine what actions are allowed.

/**
 * The current phase of the turn system. This is used to determine what actions are allowed.
 */
UENUM(BlueprintType)
enum class ETurnPhase : uint8
{
	// No turn has started yet
	NotStarted,
	// The active player can use an item or skip
	ItemChoice,     
	// Waiting for the item to finish being used
	UsingItem,       
	// The active player is ready for the slot machine to roll
	ReadyForSlot,     
	// Waiting for the movement slot machine to return how many spaces to move
	WaitingForSlotResult, 
	// Waiting for the player to finish moving across the board
	Moving,         
	// Waiting for the landing tiles effect to finish eg give ticket or whatever.
	ResolvingTile,   
	// Every player is playing a minigame: either the active player landed on a minigame tile, or the round is over
	PlayingMinigame,
	// The game has ended, no more turns can be taken
	GameOver,
	// The landing trap is falling. The turn waits for the impact before it can end.
	DroppingAnvil,
	ChoosingSwapPlayer,
	MonsterActing
};

/**
 * Delegate fired when a new turn starts
 * 
 * @param PlayerIndex The index of the player whose turn it
 * @param RoundNumber The current round number
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTurnStarted,
	int32,
	PlayerIndex,
	int32,
	RoundNumberu
);

/**
 * Delegate fired when the turn phase changes
 * 
 * @param NewPhase The new phase of the turn
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FPhaseChanged,
	ETurnPhase,
	NewPhase
);

/**
 * Delegate fired when the active player activates the slot machine.
 * 
 * @param PlayerIndex The index of the player who activated it
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FSlotRequested,
	int32,
	PlayerIndex
);

// Sent when the active player should move. The movement system listens for this
// and calls OnMovementFinished() when the player has finished moving.

/**
 * Delegate fired every time the turn phase changes
 * Movement system listen for this and calls OnMovementFinished() when the player has finished moving.
 * 
 * @param PlayerIndex The index of the player who should move
 * @param Steps The number of steps to move
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FMoveRequested,
	int32,
	PlayerIndex,
	int32,
	Steps
);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGameOver);

/**
 * Fired on the server when an item hits, helps or traps a player. Every player is also sent the message to show.
 *
 * @param By The player who caused it, or null (e.g. a turn skipped because of glue)
 * @param To The player it happened to, or null (e.g. a trap left on a tile)
 * @param Message What happened, e.g. "Player 1 hit Player 2 with the Confetti Cannon: -25 health"
 */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FSabotageReported, AChaosCarnivalPlayerState*, AChaosCarnivalPlayerState*, const FText&);

/**
 * Delegate fired when a player is eliminated and removed from the turn order.
 *
 * @param PlayerIndex The index of the eliminated player
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FPlayerEliminated,
	int32,
	PlayerIndex
);

/**
 * Runs the turn order:
 * whose turn it is, which phase the turn is in, and when the game ends.
 */
/** A trap waiting on a board tile for a rival to land there. */
USTRUCT()
struct FPlacedTrap
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTrapItemDefinition> Trap = nullptr;

	/** Turn index of the player who placed it. Their own trap doesn't hit them. */
	UPROPERTY()
	int32 OwnerIndex = INDEX_NONE;

	/** The trap's TrapActor shown on the tile, if it has one. */
	UPROPERTY()
	TObjectPtr<AActor> Marker = nullptr;
};

UCLASS()
class CHAOSCARNIVAL_API ATurnManager : public AActor
{
	GENERATED_BODY()

public:
	ATurnManager();

	/**
	 * Skips using an item and moves on to the slot machine (ItemChoice -> ReadyForSlot).
	 * 
	 * @param PlayerIndex The player asking (must be the active player)
	 * @return true if accepted; false if not the active player or not in ItemChoice
	 */
	UFUNCTION(BlueprintCallable, Category="Turn")
	bool SkipItem(int32 PlayerIndex);

	/**
	 * Starts using an item (ItemChoice -> UsingItem). Call OnItemUseFinished when the item is done.
	 * 
	 * @param PlayerIndex The player asking (must be the active player)
	 * @return true if accepted; false if not the active player or not in ItemChoice
	 */
	//TODO: Add which item is used and which player it targets as parameters.
	UFUNCTION(BlueprintCallable, Category = "Turn")
	bool UseItem(int32 PlayerIndex);

	/**
	 * Uses one of the player's items, then moves on to the slot machine (ItemChoice -> UsingItem -> ReadyForSlot).
	 * The server decides the target: weapons hit Target, which must be a rival's PlayerState that is still in the match;
	 * traps go on the user's current tile and utilities on the user, whatever Target is.
	 * The item's effect is applied by whoever listens to the player's ItemUseComponent OnItemUsed.
	 *
	 * @param PlayerIndex The player asking (must be the active player)
	 * @param Item The item to use (must be in the player's inventory)
	 * @param Target For weapons: the rival's PlayerState. Ignored for other items.
	 * @return true if the item was used; false if it is not this player's item choice, or the item or target is invalid
	 */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	bool UseInventoryItem(int32 PlayerIndex, UItemDefinition* Item, AActor* Target);

	/** Called when the item is done being used (UsingItem -> ReadyForSlot). */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	void OnItemUseFinished();

	/**
	 * Plays each item's use action on every machine and waits for it: the item takes effect when its hit lands, and
	 * the turn moves on when the action is done. Off: items take effect at once, with nothing shown, as tests need.
	 */
	UPROPERTY(EditAnywhere, Category = "Items")
	bool bPlayItemActions = true;

	/** How long a knocked-back player takes for each tile they are pushed back. */
	UPROPERTY(EditAnywhere, Category = "Items", meta = (ClampMin = "0", Units = "s"))
	float KnockBackSecondsPerTile = 0.2f;

	/**
	 * Activates the slot machine (ReadyForSlot -> WaitingForSlotResult).
	 * Spins the connected slot machine, if there is one, and fires OnSlotRequested.
	 * @param PlayerIndex The player asking (must be the active player)
	 * @return true if accepted; false if not the active player, not in ReadyForSlot, or the slot machine could not spin
	 */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	bool ActivateSlot(int32 PlayerIndex);

	/**
	 * Takes the slot result and asks for the player to be moved (WaitingForSlotResult -> Moving).
	 * Called automatically by a connected slot machine. Without one, call it yourself (e.g. the key tester).
	 * @param Steps How many tiles to move (must be positive)
	 */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	void OnSlotResult(int32 Steps);

	/** Called by the movement system when the player has finished moving (Moving -> ResolvingTile). */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	void OnMovementFinished();

	/**
	 * Called when the landing tile's effect is done. Ends the turn.
	 * The turn calls it by itself AutoEndTurnDelay seconds after the landing, unless a shop holds the turn.
	 */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	void OnTileResolved();

	/** Fired when a new turn starts. Bind to this for HUD updates. */
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FTurnStarted OnTurnStarted;

	/** Fired every time the turn phase changes. Bind to this for HUD updates. */
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FPhaseChanged OnPhaseChanged;

	/** Fired when the slot machine is activated. */
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FSlotRequested OnSlotRequested;

	/** Fired when the active player should move. The movement system binds to this. */
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FMoveRequested OnMoveRequested;

	/** Fired once when the game ends. */
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FGameOver OnGameOver;

	/** Fired when a player is eliminated. Bind to this for spectator setup and HUD updates. */
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FPlayerEliminated OnPlayerEliminated;

	/** Fired when an item hits, helps or traps a player (server only). */
	FSabotageReported OnSabotageReported;

	/**
	 * True if PlayerIndex is the player whose turn it is.
	 * 
	 * @param PlayerIndex Player to check
	 */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	bool IsActivePlayer(int32 PlayerIndex) const;

	/** Gets the player whose turn it is. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetActivePlayerIndex() const { return ActivePlayerIndex; }

	/** Gets the current phase of the turn. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	ETurnPhase GetCurrentPhase() const { return CurrentPhase; }

	/** Gets the current round. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetRoundNumber() const { return RoundNumber; }

	/** Gets how many rounds the game lasts. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetMaxRounds() const { return MaxRounds; }

	/** Gets how many players take turns. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetPlayerCount() const { return PlayerCount; }

	/** True once the game has ended. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool isGameOver() const { return CurrentPhase == ETurnPhase::GameOver; }

	/** True once the first turn has started (every player registered). Players joining after that only watch. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool HasMatchStarted() const { return CurrentPhase != ETurnPhase::NotStarted; }

	/** True once every player has finished their turn in the final round (the normal match end). */
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool HasReachedRoundLimit() const;

	/**
	 * Removes a player from the match, for example when they die. Their turns are skipped from now on.
	 * Ends the game straight away if only one player is left (last player standing).
	 * If the eliminated player is the active player, the turn passes to the next player.
	 *
	 * @param PlayerIndex The player to eliminate
	 * @return true if eliminated; false if the index is invalid, the player is already out, or the game is not running
	 */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	bool EliminatePlayer(int32 PlayerIndex);

	/**
	 * True if the player has been eliminated.
	 *
	 * @param PlayerIndex Player to check
	 */
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool IsPlayerEliminated(int32 PlayerIndex) const { return EliminatedPlayers.Contains(PlayerIndex); }

	/** True if a trap is waiting on Tile. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool HasTrap(const AActor* Tile) const { return PlacedTraps.Contains(const_cast<AActor*>(Tile)); }

	/** How many of their next turns the player will skip, e.g. after a Glue Geyser. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetSkippedTurns(int32 PlayerIndex) const { return SkippedTurns.FindRef(PlayerIndex); }

	/** How many weapon or trap hits the player's shield will still block, e.g. after a Bubble of Trouble. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetShields(int32 PlayerIndex) const { return Shields.FindRef(PlayerIndex); }

	/** Makes a player skip their next Turns turns (server only). */
	UFUNCTION(BlueprintCallable, Category = "Turn")
	void AddSkippedTurns(int32 PlayerIndex, int32 Turns);

	void SuspendNextRound(AChaosCarnivalPlayerState& Player);
	void DropAnvil(AChaosCarnivalPlayerState& Player);
	void LaunchToTile(int32 PlayerIndex, AActor* Tile, float Duration);
	void OfferPositionSwap();

	/**
	 * Plays a sound on every player's machine, for things only the server sees, like landing on a ticket tile.
	 * Everyone hears the same take.
	 */
	void PlaySoundForEveryone(const FGameSound& Sound) const;
	bool ChooseSwapPlayer(APlayerController* Requester, int32 TargetIndex, int32 OfferedRound);

	/**
	 * Gets the PlayerState of the player with this turn index (their health, tickets and board tile).
	 *
	 * @param PlayerIndex Player to get
	 * @return The PlayerState, or null if no player has registered with this index yet
	 */
	UFUNCTION(BlueprintPure, Category = "Turn")
	AChaosCarnivalPlayerState* GetBoardPlayerState(int32 PlayerIndex) const;

	/** Gets how many players are still in the match. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetRemainingPlayerCount() const { return PlayerCount - EliminatedPlayers.Num(); }

	/** Gets the only player left in the match, or -1 while more than one player remains. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetLastPlayerStanding() const;

	/** True if a slot machine is connected. ActivateSlot then spins it, and the value the player picks becomes the slot result. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool HasSlotMachine() const;

	/** The actor tag that marks shop tiles. The manager is placed in the level, so clients can read it too. */
	UFUNCTION(BlueprintPure, Category = "Turn")
	FName GetShopTileTag() const;

	/**
	 * Server: the active player's shop is opening on their landing tile. The turn waits until they close it,
	 * instead of ending by itself after AutoEndTurnDelay.
	 * Ignored unless Controller is the active player's and the turn is in ResolvingTile.
	 *
	 * @param Controller The controller of the player whose shop is opening
	 */
	void WaitForShop(APlayerController* Controller);

	/**
	 * Server: the player closed their shop (or it could not open), so the turn ends AutoEndTurnDelay seconds from now.
	 * Ignored unless the turn is waiting for this controller's shop.
	 *
	 * @param Controller The controller of the player whose shop closed
	 */
	void ShopClosed(APlayerController* Controller);


	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Board")
	TObjectPtr<AActor> StartTile = nullptr;


	void RegisterPlayer(APlayerController* NewPlayer);

	/**
	 * Server: a player left the game (called from the GameMode's Logout, while their PlayerState is still valid).
	 * During the match they forfeit like an eliminated player: their turns are skipped, the turn passes on if it was
	 * theirs, and the game ends if only one player is left. Before the first turn, the board stops waiting for them.
	 * Players who were only watching are ignored.
	 *
	 * @param Player The controller of the player who is leaving
	 */
	void HandlePlayerLeft(APlayerController* Player);

	bool MoveActivePlayerAlongBoard(int32 Steps);
	bool ChooseBoardPath(APlayerController* RequestingPlayer, int32 ChoiceIndex, int32 RequestId);

	/**
	 * Server: the active player picks which rolled value to move (WaitingForSlotResult -> Moving through the
	 * slot machine's ChooseMove and OnSlotResult). Only accepts the value offered with ClientOfferSlotChoices.
	 *
	 * @param RequestingPlayer The controller that sent the choice (must be the active player's)
	 * @param ReelIndex Which reel's value to move (0-based), or after three of a kind which jackpot move (FSlotChoiceOption::ReelIndex)
	 * @param RequestId The id sent with the offer, so a stale answer from an earlier spin is ignored
	 * @return true if accepted
	 */
	bool ChooseSlotValue(APlayerController* RequestingPlayer, int32 ReelIndex, int32 RequestId);


protected:
	/** Connects the slot machine and registers players already present in the world. */
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class ABoardMonsterManager;
	UPROPERTY(EditInstanceOnly, Category="Board")
	TObjectPtr<ABoardMonsterManager> MonsterManager;
	void ResolveBoardLanding(TWeakObjectPtr<AActor> LandingTile);
	void StartTileMinigame(TWeakObjectPtr<AActor> LandingTile);
	void StartTurn();
	void HandleAnvilImpact(TWeakObjectPtr<AChaosCarnivalPlayerState> Target);
	bool CanSwapWith(int32 TargetIndex) const;
	TWeakObjectPtr<AChaosCarnivalPlayerController> SwapChooser;
	void SetPhase(ETurnPhase NewPhase);

	/**
	 * Server: starts the countdown to the end of the turn again, or stops it. It only runs in ResolvingTile while no
	 * shop holds the turn. SetPhase calls this on every phase change, so the countdown starts again whenever the turn
	 * comes back to ResolvingTile, e.g. after an anvil, a monster or a swap.
	 */
	void UpdateAutoEndTurn();

	/** Ends the turn (OnTileResolved) AutoEndTurnDelay seconds after the landing. */
	FTimerHandle AutoEndTurnTimer;

	/** The player whose open shop holds the turn in ResolvingTile, or null (server only). */
	TWeakObjectPtr<APlayerController> ShopWaitingFor;

	/** Applies the effect of an item the player at UserIndex just used on Target (server only). */
	void ApplyItemEffect(int32 UserIndex, UItemDefinition* Item, AActor* Target);

	/** Applies the item being used, when its hit lands in the use action, then waits for the action to end. */
	void ApplyPendingItem();

	/** Moves on to the slot machine once the item's use action is done. */
	void FinishItemAction();

	/** Stops waiting for an item's use action, without applying the item. For turns that end early. */
	void CancelItemAction();

	/** Tells every player's machine to play the item's use action on the user's pawn. */
	void ShowItemUse(int32 UserIndex, const UItemDefinition* Item, AActor* Target);

	/** Tells every player's machine to show Victim being hit by Item. See ClientPlayItemHit for Amount. */
	void ShowItemHit(AChaosCarnivalPlayerState* Victim, const UItemDefinition* Item, int32 Amount, bool bBlocked);

	/** Where a trap the player at OwnerIndex puts down shows up: in front of them, as the use action leaves it. */
	FTransform GetTrapDropTransform(int32 OwnerIndex, const UTrapItemDefinition& Trap, const AActor& Tile) const;

	/** Hits Victim with Weapon: damage, tickets stolen for the user, or pushed back along the board. */
	void ApplyWeaponEffect(int32 UserIndex, const class UWeaponItemDefinition& Weapon, AChaosCarnivalPlayerState* Victim);

	/** Moves a player Steps tiles back along the board, stopping at the start tile. Returns how many tiles they moved. */
	int32 PushPlayerBack(int32 PlayerIndex, int32 Steps);

	/** Leaves Trap on Tile until a rival lands there, showing its TrapActor if it has one. */
	void PlaceTrap(int32 OwnerIndex, UTrapItemDefinition& Trap, AActor* Tile);

	/** Sets off the trap on Tile if there is one and PlayerIndex didn't place it, then removes it. */
	void TriggerTrap(int32 PlayerIndex, AActor* Tile);

	/** If the player has a turn to skip, uses it up and returns true. */
	bool ConsumeSkippedTurn(int32 PlayerIndex);

	/** Gives the user extra steps this turn, a shield, or extra spins this turn. */
	void ApplyUtilityEffect(int32 UserIndex, const UUtilityItemDefinition& Utility);

	/** If the player has a shield, uses it up to block a hit and returns true. */
	bool BlockHitWithShield(int32 PlayerIndex);

	/** Uses one of this turn's extra spins: drops the offered values and spins the reels again. */
	bool SpinSlotAgain();

	/** Tells every player what an item did, so they see who caused it and who it hit. Fires OnSabotageReported. */
	void ReportSabotage(AChaosCarnivalPlayerState* By, AChaosCarnivalPlayerState* To, const FText& Message, bool bMonsterMessage = false);

	/** The name shown for a player in sabotage messages: their player name, or "Player N" if they have none. */
	FText GetPlayerLabel(int32 PlayerIndex) const;
	void EndTurn();
	void EndRound();
	void StartNextRound();
	void EndGame();
	void StartNextTile();

	FVector GetTileStandingLocation(AActor* Tile, int32 PlayerIndex) const;
	void RefreshTilePositions(AActor* Tile);
	void CompleteTileStep();
	void FinishBoardMovement();

	/**
	 * @brief Gets the direction the player walked into their current tile, flattened to 2D: from their PreviousTile
	 * to their CurrentTile. Falls back to the way their pawn faces when there is no previous tile that leads to the
	 * current one, e.g. before their first step.
	 * @param PlayerIndex The player
	 * @return A 2D unit vector, or zero if the player has neither a usable previous tile nor a pawn
	 */
	FVector GetHeadingIntoCurrentTile(int32 PlayerIndex) const;

	/** Writes each player's turn index and active-turn flag to their PlayerState, so clients can see it. */
	void UpdatePlayerStatuses();

	/** True while a player is taking their turn (not before the first turn, during the minigame or after the game). */
	bool IsTurnRunning() const;

	/** Copies the phase, active player and round to the ChaosCarnivalGameState, so clients can see them. */
	void PushTurnStateToGameState();

	/** Stops any board movement or path choice that is still running, without finishing the move. */
	void CancelBoardMovement();
	FTimerHandle BoardMovementTimer;

	/** Waits for the hit, then the end, of the item's use action. */
	FTimerHandle ItemActionTimer;

	/** The item being used, its target and its user, until it takes effect (server only). */
	UPROPERTY(Transient)
	TObjectPtr<UItemDefinition> PendingItem;

	UPROPERTY(Transient)
	TObjectPtr<AActor> PendingItemTarget;

	int32 PendingItemUser = INDEX_NONE;

	UPROPERTY(Transient)
	TObjectPtr<AActor> MovementDestination;

	UPROPERTY(Transient)
	TObjectPtr<APawn> MovingPawn;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> PendingPathChoices;

	UPROPERTY(Transient)
	TObjectPtr<AActor> SelectedNextTile;

	int32 PathChoiceRequestId = 0;

	friend class FBoardTileMovementTest;
	friend class FBoardPortalTest;
	friend class FBoardPlayerCountTest;
	friend class FSlotValueChoiceTest;
	friend class FMinigameTileTest;
	friend class FKnellmareMinigameTest;
	friend class FSuspensionTileTest;
	friend class FItemUseTest;
	friend class FWeaponEffectsTest;
	friend class FWeaponKnockoutTest;
	friend struct FItemTestBoard;
	friend class FTrapEffectsTest;
	friend class FUtilityEffectsTest;
	friend class FItemActionTest;
	friend class FShopTileTest;
	friend class FPlayerCharacterTest;
	friend class FPlayerLeaveTest;
	friend class ATurnSystemKeyTester;

	UFUNCTION()
	void HandleMoveChosen(int32 MoveAmount);

	/** Offers the rolled values to the active player's own UI (bUseUmgSlotChoice). */
	UFUNCTION()
	void HandleSpinFinished(const TArray<int32>& Values);

	/** Ends the slot value offer, if one is open, and tells the player's machine to close it. */
	void ClearSlotChoiceOffer();

	/**
	 * Called when a turn ends early: closes the offer and frees a slot machine that is still waiting for a value,
	 * so the next player can spin. The freed value is thrown away instead of moving anyone.
	 */
	void CancelSlotChoice();

	/** True between ClientOfferSlotChoices and the choice (or the turn ending). */
	bool bSlotChoicePending = false;

	/** True while CancelSlotChoice frees the slot machine, so HandleMoveChosen ignores that value. */
	bool bDiscardingSlotChoice = false;

	int32 SlotChoiceRequestId = 0;

	/** The player the open slot value offer was sent to. */
	TWeakObjectPtr<AChaosCarnivalPlayerController> SlotChoicePlayer;

	/** Listens for a registered player's death, so it eliminates them. */
	void RegisterPlayerState(AChaosCarnivalPlayerState* PlayerState);

	/**
	 * Gives a registered player a random character that no other registered player has.
	 * A player who already has a character nobody else uses keeps it. Characters are reused only when there are
	 * more players than characters.
	 */
	void AssignCharacter(AChaosCarnivalPlayerState* PlayerState) const;

	/** Eliminates the player whose health reached zero. */
	UFUNCTION()
	void HandlePlayerDied(AActor* DeadActor);

	/**
	 * Called when a minigame is over and the players are back on the board.
	 * Ends the turn after a minigame tile's minigame, or starts the next round after the end-of-round minigame.
	 */
	UFUNCTION()
	void HandleMinigameEnded();

	/** Optional board actor. If unset, use the placed TileManager or spawn one with the board defaults. */
	UPROPERTY(EditInstanceOnly, Category = "Board")
	TObjectPtr<ATileManager> TileManager;

	/** Uses the player count from the launch options, if the GameMode was given one. */
	void ApplyRequestedPlayerCount();

	/** Uses the round count the host chose in the lobby (the "Rounds" launch option), if the GameMode was given one. */
	void ApplyRequestedRoundCount();

	/** Most players the board supports. RegisterPlayer has start positions for four players. */
	static constexpr int32 MaxPlayerCount = 4;

	/** How many players take turns. Overridden by the "Players" launch option, see AChaosCarnivalGameModeBase. */
	UPROPERTY(EditAnywhere, Category = "Turn", meta = (ClampMin = "1", ClampMax = "4"))
	int32 PlayerCount = 2;

	/**
	 * Rounds before the match ends and the player with the most Joker Cards wins. Set it to 1 to test the ending quickly.
	 * Overridden by the "Rounds" launch option, which the lobby sets to the host's choice of 10, 15 or 20.
	 */
	UPROPERTY(EditAnywhere, Category = "Turn", meta = (ClampMin = "1"))
	int32 MaxRounds = 10;

	/**
	 * Seconds after the landing before the turn passes to the next player by itself, so everyone sees what the tile
	 * did. An open shop holds the turn until it closes. 0 turns it off: then only a call to OnTileResolved ends the turn.
	 */
	UPROPERTY(EditAnywhere, Category = "Turn", meta = (ClampMin = "0", Units = "s"))
	float AutoEndTurnDelay = 2.f;

	UPROPERTY(EditAnywhere, Category = "Turn")
	TObjectPtr<AActor> SlotMachineActor;

	/**
	 * If true, the active player picks the rolled value in their own Slot Choice panel (on their machine), and the
	 * slot machine's built-in prompt is turned off. If false, the built-in prompt opens on the server's screen, as before.
	 */
	UPROPERTY(EditAnywhere, Category = "Turn")
	bool bUseUmgSlotChoice = true;

	/**
	 * Starts a minigame at the end of every round, and when the active player lands on a tile tagged MinigameTileTag.
	 * Leave empty to play without minigames.
	 */
	UPROPERTY(EditAnywhere, Category = "Turn")
	TObjectPtr<AMinigameManager> MinigameManager;

	// Serialized settings from boards saved before tile rules moved to ATileManager.
	UPROPERTY()
	FName MinigameTileTag = TEXT("MinigameTile");

	UPROPERTY()
	FName BlueTileTag = TEXT("BlueTile");

	UPROPERTY()
	FName RedTileTag = TEXT("RedTile");

	UPROPERTY()
	FName ShopTileTag = TEXT("ShopTile");

	UPROPERTY()
	int32 TileTicketAmount = 3;

	/** True while the minigame being played was started by a minigame tile, false for the end-of-round minigame. */
	bool bPlayingTileMinigame = false;

	UPROPERTY(VisibleAnywhere, Category="Turn")
	ETurnPhase CurrentPhase = ETurnPhase::NotStarted;

	/** Players who are out of the match. Their turns are skipped. */
	UPROPERTY(VisibleAnywhere, Category = "Turn")
	TSet<int32> EliminatedPlayers;

	/** Traps waiting on the board, by tile (server only). */
	UPROPERTY()
	TMap<TObjectPtr<AActor>, FPlacedTrap> PlacedTraps;

	/** How many of their next turns each player skips, by turn index (server only). */
	TMap<int32, int32> SkippedTurns;

	/** How many weapon or trap hits each player's shield still blocks, by turn index (server only). */
	TMap<int32, int32> Shields;

	/** Extra steps added to the active player's move this turn (server only). */
	int32 TurnBonusSteps = 0;

	/** Extra spins the active player may still take this turn (server only). */
	int32 TurnExtraSpins = 0;

	int32 ActivePlayerIndex = 0;
	int32 RoundNumber = 1;
	int32 PendingMovementSteps = 0;

	UPROPERTY(Transient)
	TObjectPtr<USlotMachineMechanic> SlotMachine;


	UPROPERTY(Transient)
	TArray<TObjectPtr<APlayerController>> RegisteredPlayers;

	UPROPERTY(EditInstanceOnly, Category = "Board")
	float PawnHeightOffset = 90.0f;

	UPROPERTY(EditAnywhere, Category = "Board", meta = (ClampMin = "0.05", Units = "s"))
	float TileStepInterval = 0.35f;

	/**
	 * Seconds from the slot result to the first step, e.g. so the camera is back from the slot machine before the
	 * pawn sets off (MP_Island's level Blueprint takes 0.7 s to the casino doors and 0.75 s back to the player).
	 * 0 waits the usual TileStepInterval.
	 */
	UPROPERTY(EditAnywhere, Category = "Board", meta = (ClampMin = "0", Units = "s"))
	float MoveStartDelay = 0.0f;
};
