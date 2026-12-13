#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TurnSystem/BoardPathTypes.h"
#include "TurnSystem/SlotChoiceTypes.h"
#include "ChaosCarnivalPlayerController.generated.h"

class AChaosCarnivalGameState;
class ATurnManager;
class ABoardMonster;
class UItemDefinition;
class ULightComponent;
enum class ETurnPhase : uint8;

/**
 * @brief Fired on the choosing player's machine when they reach a fork.
 * @param Options The paths, sorted left to right as seen walking into the fork.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBoardPathsOffered, const TArray<FBoardPathOption>&, Options);

/** @brief Fired on the choosing player's machine when the fork choice is over (chosen, or cancelled by the server). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBoardPathsCleared);

/**
 * @brief Fired on the active player's machine when the slot machine stopped and they must pick a value.
 * @param Options One per reel, left to right.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSlotChoicesOffered, const TArray<FSlotChoiceOption>&, Options);

/** @brief Fired on the active player's machine when the slot value choice is over (chosen, or the turn ended). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSlotChoicesCleared);

UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AChaosCarnivalPlayerController();

	UFUNCTION(BlueprintCallable, Category="Board|Monsters")
	void StrikeBoardMonster();
	void InvalidateBoardPathCache() { TilesToNextShopFrom.Reset(); }
	UFUNCTION(Server, Reliable)
	void ServerStrikeBoardMonster(ABoardMonster* Expected, int32 Round);

	/** Labels are indexed by board seat. An empty list dismisses the picker. */
	UFUNCTION(Client, Reliable)
	void ClientShowSwapPlayers(const TArray<FText>& Names, int32 OfferedRound);

	UFUNCTION(Server, Reliable, BlueprintCallable, Category="Board")
	void ServerChooseSwapPlayer(int32 TargetIndex, int32 OfferedRound);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<class UShopTransactionComponent> Shop;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<class UInventoryComponent> Inventory;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<class UItemUseComponent> ItemUse;

	/**
	 * @brief Server to the active player's machine: they reached a fork and must choose a path.
	 * Works out Left / Straight / Right relative to the way the player walked into the fork, and fires OnBoardPathsOffered.
	 * @param Labels Tile names, only for the log.
	 * @param ChoiceTiles The tile each path leads to, in the server's choice order. Index = ChoiceIndex.
	 * @param ForkLocation Where the fork tile stands. The paths are measured from there, so every player gets the same labels.
	 * @param HeadingRight The right vector of the way the player walked into the fork (ATurnManager::GetHeadingIntoCurrentTile).
	 * @param PlayerIndex Board index of the choosing player.
	 * @param RequestId Sent back with the choice, so the server can ignore stale answers.
	 */
	UFUNCTION(Client, Reliable)
	void ClientOfferBoardPaths(const TArray<FString>& Labels, const TArray<AActor*>& ChoiceTiles,
		const FVector& ForkLocation, const FVector& HeadingRight, int32 PlayerIndex, int32 RequestId);

	/** @brief Server to the active player's machine: the fork choice is over. Fires OnBoardPathsCleared. */
	UFUNCTION(Client, Reliable)
	void ClientClearBoardPaths();

	UFUNCTION(Server, Reliable)
	void ServerChooseBoardPath(int32 ChoiceIndex, int32 RequestId);

	/**
	 * @brief Sends the player's path choice to the server. Keys 1-9 call this too.
	 * Does nothing unless ChoiceIndex is one of the pending paths, so a second click or key press is ignored.
	 * @param ChoiceIndex FBoardPathOption::ChoiceIndex of the chosen path (not its position on screen).
	 */
	UFUNCTION(BlueprintCallable, Category="Board Path")
	void ChooseBoardPath(int32 ChoiceIndex);

	/** @brief True while this player has a fork choice to make. */
	UFUNCTION(BlueprintPure, Category="Board Path")
	bool HasPendingBoardPaths() const { return !PendingBoardPaths.IsEmpty(); }

	/** @brief The paths of the current fork, sorted left to right. Empty when there is no choice to make. */
	UFUNCTION(BlueprintPure, Category="Board Path")
	const TArray<FBoardPathOption>& GetPendingBoardPaths() const { return PendingBoardPaths; }

	/** @brief Fired when this player reaches a fork, on their own machine. */
	UPROPERTY(BlueprintAssignable, Category="Board Path")
	FOnBoardPathsOffered OnBoardPathsOffered;

	/** @brief Fired when the fork choice is over, on the choosing player's machine. */
	UPROPERTY(BlueprintAssignable, Category="Board Path")
	FOnBoardPathsCleared OnBoardPathsCleared;

	/**
	 * @brief Asks the server to skip using an item (ItemChoice -> ReadyForSlot) for this player.
	 * The server uses this player's own board index; the TurnManager rejects it if it is not their turn or phase.
	 */
	UFUNCTION(Server, Reliable)
	void ServerRequestSkipItem();

	/** @brief Asks the server to spin the slot machine (ReadyForSlot -> WaitingForSlotResult) for this player. */
	UFUNCTION(Server, Reliable)
	void ServerRequestSpin();

	/** @brief UI: skip using an item this turn. The server checks that it is this player's turn. */
	UFUNCTION(BlueprintCallable, Category="Turn Actions")
	void RequestSkipItem();

	/**
	 * @brief Asks the server to use one of this player's items (ItemChoice -> ReadyForSlot).
	 * The TurnManager rejects it if it is not their turn or phase, or the item or target is invalid.
	 */
	UFUNCTION(Server, Reliable)
	void ServerRequestUseItem(UItemDefinition* Item, AActor* Target);

	/**
	 * @brief UI: use an item this turn. The server checks that it is this player's turn.
	 * @param Item An item in this player's inventory.
	 * @param Target For weapons: the rival's PlayerState. Traps go on this player's tile and utilities on this player.
	 */
	UFUNCTION(BlueprintCallable, Category="Turn Actions")
	void RequestUseItem(UItemDefinition* Item, AActor* Target);

	/** @brief UI: spin the slot machine. The server checks that it is this player's turn. */
	UFUNCTION(BlueprintCallable, Category="Turn Actions")
	void RequestSpin();

	/** @brief Asks the server to mark this player as ready for the minigame on the ready-up screen. */
	UFUNCTION(Server, Reliable)
	void ServerRequestReadyForMinigame();

	/** @brief UI: the Ready button on the minigame ready-up screen. */
	UFUNCTION(BlueprintCallable, Category="Minigame")
	void RequestReadyForMinigame();

	/**
	 * @brief Where this player sees from. The server also uses it to pick what to send them.
	 * While the server has them watch another player's pawn (AMinigameManager shows a minigame to the players who are
	 * not in it), the server sees them at that pawn, so they get what is around it.
	 */
	virtual void GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const override;

	/**
	 * @brief Server to the active player's machine: the reels stopped, pick which value to move.
	 * Stores the options and fires OnSlotChoicesOffered.
	 * @param Options One per reel, left to right.
	 * @param RequestId Sent back with the choice, so the server can ignore stale answers.
	 */
	UFUNCTION(Client, Reliable)
	void ClientOfferSlotChoices(const TArray<FSlotChoiceOption>& Options, int32 RequestId);

	/** @brief Server to the active player's machine: the slot value choice is over. Fires OnSlotChoicesCleared. */
	UFUNCTION(Client, Reliable)
	void ClientClearSlotChoices();

	/**
	 * @brief Server to every player's machine: an item hit, helped or trapped someone. The HUD shows the message.
	 * @param By The player who caused it, or null.
	 * @param To The player it happened to, or null.
	 * @param Message What happened, e.g. "Player 1 hit Player 2 with the Confetti Cannon: -25 health."
	 */
	UFUNCTION(Client, Reliable)
	void ClientShowSabotageMessage(APlayerState* By, APlayerState* To, const FText& Message, bool bMonsterMessage);

	/**
	 * @brief Server to every player's machine: a player uses an item. Plays its use action on their pawn.
	 * @param User The player using the item.
	 * @param Item The item used.
	 * @param Target The rival a weapon is used on, who the user turns to. Null for other items.
	 */
	UFUNCTION(Client, Reliable)
	void ClientPlayItemUse(APlayerState* User, const UItemDefinition* Item, APlayerState* Target);

	/**
	 * @brief Server to every player's machine: a weapon or trap hit a player. Shows the hit on their pawn.
	 * @param Victim The player hit.
	 * @param Item The weapon or trap.
	 * @param Amount What it did: health taken, tickets stolen, tiles pushed back or turns to skip.
	 *        If blocked: how many shields the victim has left.
	 * @param bBlocked The victim's shield took the hit.
	 */
	UFUNCTION(Client, Reliable)
	void ClientPlayItemHit(APlayerState* Victim, const UItemDefinition* Item, int32 Amount, bool bBlocked);

	UFUNCTION(Server, Reliable)
	void ServerChooseSlotValue(int32 ReelIndex, int32 RequestId);

	/**
	 * @brief Scream Coaster: sends this player's mic loudness to the server, a few times per second.
	 * Sent through the controller instead of the minigame's player component: the server removes that component
	 * the moment the minigame ends, and a report still on its way to a removed component makes the server drop
	 * the player. Unreliable: a lost report is replaced by the next one 0.1 s later.
	 * @param Loudness How loud the player is, from 0 to 1.
	 */
	UFUNCTION(Server, Unreliable)
	void ServerReportScreamLoudness(float Loudness);

	/**
	 * @brief Sends the player's slot value choice to the server, once.
	 * Does nothing unless ReelIndex is one of the pending options, so a second click is ignored.
	 * @param ReelIndex FSlotChoiceOption::ReelIndex of the chosen value.
	 */
	UFUNCTION(BlueprintCallable, Category="Slot Choice")
	void ChooseSlotValue(int32 ReelIndex);

	/** @brief True while this player has a slot value to pick. */
	UFUNCTION(BlueprintPure, Category="Slot Choice")
	bool HasPendingSlotChoices() const { return !PendingSlotChoices.IsEmpty(); }

	/** @brief The values this player can pick, one per reel. Empty when there is no choice to make. */
	UFUNCTION(BlueprintPure, Category="Slot Choice")
	const TArray<FSlotChoiceOption>& GetPendingSlotChoices() const { return PendingSlotChoices; }

	/** @brief Fired when this player must pick a slot value, on their own machine. */
	UPROPERTY(BlueprintAssignable, Category="Slot Choice")
	FOnSlotChoicesOffered OnSlotChoicesOffered;

	/** @brief Fired when the slot value choice is over, on the choosing player's machine. */
	UPROPERTY(BlueprintAssignable, Category="Slot Choice")
	FOnSlotChoicesCleared OnSlotChoicesCleared;

	/**
	 * @brief Asks for the mouse cursor and clickable UI, for example while a HUD panel is open.
	 * While at least one request is open the input mode is Game and UI and the cursor is shown;
	 * the game keeps its keyboard input (e.g. keys 1-9 for path choice).
	 * Adding the same requester twice counts once. Only works on the local player's own controller.
	 * @param Requester Whoever needs the cursor, usually the widget itself. Pass the same object to RemoveUIInputRequest.
	 */
	UFUNCTION(BlueprintCallable, Category="UI Input")
	void AddUIInputRequest(UObject* Requester);

	/**
	 * @brief Ends a request made with AddUIInputRequest. When the last one ends,
	 * the input mode goes back to Game Only and the cursor is hidden.
	 * Removing a requester that has no open request does nothing.
	 * @param Requester The object that made the request.
	 */
	UFUNCTION(BlueprintCallable, Category="UI Input")
	void RemoveUIInputRequest(UObject* Requester);

	/** @brief True while at least one requester that still exists wants the cursor and clickable UI. */
	UFUNCTION(BlueprintPure, Category="UI Input")
	bool HasUIInputRequests() const;

	/**
	 * @brief Sets the input mode again from the open requests: Game and UI with the cursor while there are any,
	 * Game Only without. Call after a widget changed the input mode itself, e.g. the shop when it closes.
	 */
	UFUNCTION(BlueprintCallable, Category="UI Input")
	void RefreshUIInputMode();

#if !UE_BUILD_SHIPPING
	/** Test shortcut (B): opens the shop anywhere, framing the player's current tile. */
	void OpenShopForTesting();
#endif

	/**
	 * @brief Opens or closes the pause menu (Esc). Closes the settings screen first if it is open.
	 * Does nothing without a Pause Menu Panel Class in the project settings. Local player only.
	 */
	UFUNCTION(BlueprintCallable, Category="Pause Menu")
	void TogglePauseMenu();

	/**
	 * @brief Switches this player's view to the map camera above the board (M), or back to their own camera.
	 * Opens during Item Choice and Ready For Slot, and while this player chooses a fork or a slot value.
	 * Any player can look; it only changes their own view.
	 */
	UFUNCTION(BlueprintCallable, Category="Map View")
	void ToggleMapView();

	/** @brief True while this player is looking through the map camera. */
	UFUNCTION(BlueprintPure, Category="Map View")
	bool IsShowingMap() const { return bShowingMap; }

	FSimpleMulticastDelegate OnMapViewChanged;

	/**
	 * @brief The fewest tiles this player must move to land on a shop tile, down any path at a fork.
	 * The tile they stand on does not count, so on a shop it gives the distance to the next one.
	 * Works on any machine. Cached until the player's tile changes, so it is cheap to bind in a widget.
	 * @return The number of tiles, or INDEX_NONE if the player's tile is unknown or no shop lies ahead.
	 */
	UFUNCTION(BlueprintPure, Category="Map View")
	int32 GetTilesToNextShop() const;

	/**
	 * @brief GetTilesToNextShop as text for the HUD: "Next shop: 3 tiles", or "No shop ahead".
	 * @return Empty if the player's tile is not known yet.
	 */
	UFUNCTION(BlueprintPure, Category="Map View")
	FText GetTilesToNextShopText() const;

protected:
	virtual void SetupInputComponent() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** @brief Glides the map camera towards its zoom target. Runs for the local player only. */
	virtual void PlayerTick(float DeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<class USwapPlayerWidget> SwapPrompt;
	void HideSwapPrompt();

	/** @brief The paths of the current fork, sorted left to right. Empty when there is no choice to make. */
	UPROPERTY(Transient)
	TArray<FBoardPathOption> PendingBoardPaths;

	int32 PendingPathRequestId = 0;

	/** @brief Forgets the pending fork, removes the debug message and fires OnBoardPathsCleared if a fork was pending. */
	void ClearPendingBoardPaths();

	/** @brief True if the HUD has a path decision panel, which then replaces the on-screen debug message. */
	bool HasPathDecisionPanel() const;

	/** @brief The values offered after the last spin, one per reel. Empty when there is no choice to make. */
	UPROPERTY(Transient)
	TArray<FSlotChoiceOption> PendingSlotChoices;

	int32 PendingSlotRequestId = 0;

	/** @brief Forgets the pending slot values, removes the warning message and fires OnSlotChoicesCleared if any were pending. */
	void ClearPendingSlotChoices();

	/**
	 * @brief The match's TurnManager, or null if the level has none. It is placed in the level, so clients find it too,
	 * but only the server's runs the turns.
	 */
	ATurnManager* FindTurnManager() const;

	/** @brief Server: this player's board index from their PlayerState, or INDEX_NONE. Never taken from the client. */
	int32 GetServerBoardPlayerIndex() const;

	/** @brief True in the main menu or lobby level (from the project settings), where the pause menu must not open. */
	bool IsInMenuLevel() const;

	/** @brief Drops requesters that were destroyed without removing their request. */
	void RemoveStaleUIInputRequests();

	/** @brief Switches between Game and UI with cursor (true) and Game Only without cursor (false). */
	void ApplyUIInputMode(bool bUIInput);

	/** @brief Everything that currently wants the cursor. Weak, so a destroyed requester never keeps it on. */
	TSet<TWeakObjectPtr<UObject>> UIInputRequesters;

	/** @brief True while this controller has switched to Game and UI for the requesters. */
	bool bUIInputModeActive = false;

	/** @brief Actor tag of the camera above the board that the map view looks through. */
	UPROPERTY(EditDefaultsOnly, Category="Map View")
	FName MapCameraTag = TEXT("MapCamera");

	/** @brief Seconds the view takes to glide to the map camera and back. */
	UPROPERTY(EditDefaultsOnly, Category="Map View", meta=(ClampMin="0", Units="s"))
	float MapViewBlendTime = 0.5f;

	/** @brief True while this player is looking through the map camera. */
	bool bShowingMap = false;

	/** @brief What the player looked through before the map, e.g. their pawn or the slot machine camera. */
	TWeakObjectPtr<AActor> ViewTargetBeforeMap;

	/** @brief The tile CachedTilesToNextShop was worked out from. GetTilesToNextShop works it out again when the player's tile changes. */
	mutable TWeakObjectPtr<AActor> TilesToNextShopFrom;

	/** @brief GetTilesToNextShop's result for TilesToNextShopFrom. */
	mutable int32 CachedTilesToNextShop = INDEX_NONE;

	/** @brief The game state listened to while the map is shown, to close it when the phase moves on. */
	TWeakObjectPtr<AChaosCarnivalGameState> MapViewGameState;

	/** @brief True during Item Choice and Ready For Slot, the phases the map view always opens in. */
	static bool CanShowMapInPhase(ETurnPhase Phase);

	/** @brief True in the map phases, or while this player has a fork or slot value to choose. */
	bool CanShowMap(ETurnPhase Phase) const;

	/** @brief Closes the map view if it is open and no longer allowed, e.g. after the fork is chosen. */
	void CloseMapIfNotAllowed();

	/** @brief Actor tag of the lights that only shine while the map view is open, e.g. a spot light on the map camera. */
	UPROPERTY(EditDefaultsOnly, Category="Map View")
	FName MapLightTag = TEXT("MapLight");

	/** @brief Turns the lights tagged MapLightTag on or off, on this machine only. */
	void SetMapLightsOn(bool bOn);

	/** @brief Glides back to the camera used before the map (or the pawn) and stops listening for phase changes. */
	void CloseMapView();

	/** @brief Closes the map view when the phase moves on, e.g. when the slot machine is spun. */
	UFUNCTION()
	void HandleTurnStateChangedForMap(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber);

	/**
	 * @brief How far the map view can zoom in, as a part of the distance from the map camera to the board.
	 * 0.7 lets the camera move 70 % of the way down. Higher than about 0.9 can clip into tall props.
	 */
	UPROPERTY(EditDefaultsOnly, Category="Map View", meta=(ClampMin="0", ClampMax="0.95"))
	float MapMaxZoom = 0.7f;

	/** @brief Mouse wheel clicks from fully zoomed out to fully zoomed in. */
	UPROPERTY(EditDefaultsOnly, Category="Map View", meta=(ClampMin="1"))
	int32 MapZoomSteps = 6;

	/** @brief How fast the map camera glides to a new zoom. Higher is snappier; 0 jumps at once. */
	UPROPERTY(EditDefaultsOnly, Category="Map View", meta=(ClampMin="0"))
	float MapZoomSpeed = 10.f;

	/** @brief The map camera being zoomed. Only this machine's copy is moved, so other players are not affected. */
	TWeakObjectPtr<AActor> ZoomedMapCamera;

	/** @brief Where the map camera was placed in the level. Zooming fully out returns it here. */
	FVector MapCameraHomeLocation = FVector::ZeroVector;

	/** @brief Where the map camera glides to. Set back to MapCameraHomeLocation when the map closes. */
	FVector MapCameraZoomTarget = FVector::ZeroVector;

	/** @brief Distance from the map camera's home to the board straight ahead, which MapMaxZoom is a part of. */
	float MapCameraBoardDistance = 0.f;

	/**
	 * @brief Each map light's brightness as set in the level, saved the first time the map opens.
	 * Never saved again, so a light still dimmed from the last zoom is not taken as its normal brightness.
	 */
	TMap<TWeakObjectPtr<ULightComponent>, float> MapLightBaseIntensities;

	/**
	 * @brief Dims the map lights as the map camera moves in, by (1 - zoom)². A light on the camera then lights the
	 * board the same at every zoom, since light falls off with the square of the distance.
	 */
	void UpdateMapLightsForZoom();

	/** @brief Puts every map light back to its brightness from the level. */
	void RestoreMapLightIntensities();

	/** @brief Remembers Camera as the one to zoom and measures how far below it the board is. Once per camera. */
	void PrepareMapZoom(AActor* Camera);

	/** @brief Mouse wheel up: moves the map camera towards the point under the cursor. Only while the map is shown. */
	void ZoomMapIn();

	/** @brief Mouse wheel down: moves the map camera back towards its home. Only while the map is shown. */
	void ZoomMapOut();

	/** @brief Moves the zoom target one wheel step in (true) or out (false). */
	void StepMapZoom(bool bZoomIn);
};
