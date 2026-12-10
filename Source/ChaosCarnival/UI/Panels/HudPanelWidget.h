#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TurnSystem/TurnManager.h"
#include "HudPanelWidget.generated.h"

class AChaosCarnivalGameState;
class AChaosCarnivalPlayerController;
class AChaosCarnivalPlayerState;

/**
 * @brief Base class for interactive HUD panels (action buttons, inventory, path choice, shop...).
 *
 * AChaosCarnivalHUD creates one of each panel class set in Project Settings > Game > Chaos Carnival > HUD | Panels
 * and adds it to the screen hidden. A panel decides itself when to appear, usually from OnTurnStateChanged,
 * and opens and closes with ShowPanel / HidePanel, which also show and hide the mouse cursor.
 *
 * Panels cover the whole screen and place their own content. Make the Widget Blueprint's root a Canvas Panel
 * with Visibility "Not Hit-Testable (Self Only)", so clicks outside the panel's content reach the game and
 * the other panels. See UI/Panels/README.md.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UHudPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Shows the panel. If it takes mouse input, the cursor appears and its buttons can be clicked.
	 * Does nothing if the panel is already shown.
	 */
	UFUNCTION(BlueprintCallable, Category="HUD Panel")
	void ShowPanel();

	/**
	 * @brief Hides (collapses) the panel and gives up its cursor request.
	 * Does nothing if the panel is already hidden.
	 */
	UFUNCTION(BlueprintCallable, Category="HUD Panel")
	void HidePanel();

	/** @brief True between ShowPanel and HidePanel. */
	UFUNCTION(BlueprintPure, Category="HUD Panel")
	bool IsPanelShown() const { return bPanelShown; }

	/** @brief Gets the match's game state, or null before it has arrived on this machine. */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Turn")
	AChaosCarnivalGameState* GetChaosGameState() const;

	/** @brief Gets the current turn phase (NotStarted if the game state is not there yet). */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Turn")
	ETurnPhase GetTurnPhase() const;

	/** @brief Gets the board index of the player whose turn it is, or -1 while no turn is running. */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Turn")
	int32 GetActivePlayerIndex() const;

	/** @brief Gets the current round, starting at 1 (0 if no TurnManager has reported yet). */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Turn")
	int32 GetRoundNumber() const;

	/** @brief Gets how many rounds the match lasts: 10, 15 or 20, as chosen in the lobby (0 if not known yet). */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Turn")
	int32 GetMaxRounds() const;

	/** @brief True if it is this machine's player's turn. False if either index is unknown. */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Turn")
	bool IsLocalPlayersTurn() const;

	/** @brief Gets the PlayerState of the player who owns this panel, or null before it has arrived. */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Player")
	AChaosCarnivalPlayerState* GetLocalChaosPlayerState() const;

	/** @brief Gets the board index of the player who owns this panel, or -1 if they are not on the board. */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Player")
	int32 GetLocalBoardPlayerIndex() const;

	/** @brief Gets the PlayerController that owns this panel. Send the player's actions through it. */
	UFUNCTION(BlueprintPure, Category="HUD Panel|Player")
	AChaosCarnivalPlayerController* GetChaosPlayerController() const;

protected:
	/** @brief Starts hidden (unless bStartVisible) and starts listening for turn changes. */
	virtual void NativeConstruct() override;

	/** @brief Stops listening for turn changes and gives up the cursor request. */
	virtual void NativeDestruct() override;

	/**
	 * @brief Called when the turn phase, active player or round changes, and once as soon as the game state
	 * and this player's PlayerState are available. Override in C++ and call Super to keep the Blueprint event.
	 * @param Phase The current turn phase.
	 * @param ActivePlayerIndex Board index of the player whose turn it is, or -1 while no turn is running.
	 * @param RoundNumber The current round.
	 */
	virtual void NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber);

	/**
	 * @brief Blueprint version of NativeOnTurnStateChanged. Show or hide the panel from here,
	 * e.g. ShowPanel when IsLocalPlayersTurn and Phase is ItemChoice.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD Panel", meta=(DisplayName="On Turn State Changed"))
	void OnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber);

	/** @brief Called after ShowPanel made the panel visible. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD Panel")
	void OnPanelShown();

	/** @brief Called after HidePanel collapsed the panel. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD Panel")
	void OnPanelHidden();

	/** @brief If true, showing the panel shows the mouse cursor so its buttons can be clicked. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD Panel")
	bool bTakesMouseInput = true;

	/** @brief If true, the panel is shown as soon as it is created. Otherwise it waits for ShowPanel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD Panel")
	bool bStartVisible = false;

private:
	/** @brief Bound to AChaosCarnivalGameState::OnTurnStateChanged. */
	UFUNCTION()
	void HandleTurnStateChanged(ETurnPhase Phase, int32 InActivePlayerIndex, int32 InRoundNumber);

	/**
	 * @brief Binds to the game state once it and the local PlayerState exist, then reports the current state.
	 * @return True if bound (or already bound).
	 */
	bool TryBindTurnState();

	/** @brief Timer callback while the game state or PlayerState has not replicated yet. */
	void RetryBindTurnState();

	/** @brief Opens or closes this panel's cursor request on the owning PlayerController. */
	void SetUIInputRequested(bool bRequested);

	/** @brief The game state this panel listens to. */
	TWeakObjectPtr<AChaosCarnivalGameState> BoundGameState;

	FTimerHandle BindRetryTimer;

	/** @brief Seconds spent waiting for the game state, used to warn once if it never arrives. */
	float BindWaitSeconds = 0.f;

	bool bPanelShown = false;
	bool bHasUIInputRequest = false;
	bool bWarnedNoGameState = false;
};
