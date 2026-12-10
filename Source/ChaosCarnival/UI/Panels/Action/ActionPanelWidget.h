#pragma once

#include "CoreMinimal.h"
#include "UI/Panels/HudPanelWidget.h"
#include "ActionPanelWidget.generated.h"

class UButton;
class UTextBlock;
class UItemUseWidget;

/**
 * @brief The local player's turn buttons: Skip item, Use item, Spin and End turn.
 * Shown only on this player's turn while they can act (ItemChoice, ReadyForSlot or ResolvingTile), hidden otherwise.
 * The buttons send requests to the server; the server checks that it really is this player's turn.
 *
 * Make a Widget Blueprint with this class as parent (WBP_ActionPanel) that contains:
 * - Buttons named "SkipItemButton", "UseItemButton" and "SpinButton"
 * - optionally a Button named "EndTurnButton"
 * - optionally a Text Block named "StatusText"
 * Register it as Action Panel Class in Project Settings > Game > Chaos Carnival > HUD | Panels.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UActionPanelWidget : public UHudPanelWidget
{
	GENERATED_BODY()

protected:
	/** @brief Listens for clicks on the buttons and for changes to this player's inventory. */
	virtual void NativeOnInitialized() override;

	/** @brief Stops the re-enable timer. */
	virtual void NativeDestruct() override;

	/** @brief Shows the panel on this player's ItemChoice, ReadyForSlot or ResolvingTile and enables the buttons for that phase. */
	virtual void NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber) override;

	/** @brief True if the Use item button may be enabled in ItemChoice: this player has at least one item. */
	UFUNCTION(BlueprintNativeEvent, Category="Action Panel")
	bool CanUseItem() const;

	/**
	 * @brief Called after the panel was shown and its buttons were set up for a phase, e.g. to play an animation.
	 * @param Phase ItemChoice, ReadyForSlot or ResolvingTile.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="Action Panel")
	void OnActionStateChanged(ETurnPhase Phase);

	/** @brief Called when Use item is clicked, as the item use screen opens. */
	UFUNCTION(BlueprintImplementableEvent, Category="Action Panel")
	void OnUseItemRequested();

	/** @brief Must be named "SkipItemButton". Enabled in ItemChoice when CanUseItem is true. */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Action Panel")
	TObjectPtr<UButton> SkipItemButton;

	/** @brief Must be named "UseItemButton". Enabled in ItemChoice when CanUseItem is true. */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Action Panel")
	TObjectPtr<UButton> UseItemButton;

	/**
	 * @brief Must be named "SpinButton". Enabled in ReadyForSlot, and already in ItemChoice when CanUseItem is false:
	 * then clicking it skips the item choice and spins.
	 */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Action Panel")
	TObjectPtr<UButton> SpinButton;

	/** @brief Optional, named "EndTurnButton". Enabled in ResolvingTile (after the move). */
	UPROPERTY(meta=(BindWidgetOptional), BlueprintReadOnly, Category="Action Panel")
	TObjectPtr<UButton> EndTurnButton;

	/** @brief Optional, named "StatusText": tells the player what to do. */
	UPROPERTY(meta=(BindWidgetOptional), BlueprintReadOnly, Category="Action Panel")
	TObjectPtr<UTextBlock> StatusText;

	/**
	 * @brief After a click the buttons stay disabled until the turn state changes. If the server rejected the
	 * request (e.g. the slot machine could not spin) the state never changes, so they come back after this long.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Action Panel", meta=(ClampMin="0.5", Units="s"))
	float RequestTimeout = 3.f;

private:
	UFUNCTION()
	void HandleSkipItemClicked();

	UFUNCTION()
	void HandleUseItemClicked();

	UFUNCTION()
	void HandleSpinClicked();

	UFUNCTION()
	void HandleEndTurnClicked();

	/** @brief Sets the buttons up again in ItemChoice, e.g. when the inventory replicates after the turn state. */
	UFUNCTION()
	void HandleInventoryChanged();

	/** @brief Shows or hides the panel and enables the buttons for the current turn state. */
	void RefreshActions(ETurnPhase Phase);

	/** @brief The item use screen closed: locks the buttons if an item was sent to the server. */
	void HandleItemUseScreenClosed(bool bItemRequested);

	/** @brief Closes the item use screen if it is open. */
	void CloseItemUseScreen();

	/** @brief Disables all buttons until the next turn state change (or RequestTimeout). */
	void LockButtons();

	/** @brief Timer callback: the server did not answer a click with a turn state change. */
	void HandleRequestTimedOut();

	void SetButtonEnabled(UButton* Button, bool bEnabled);

	FTimerHandle RequestTimeoutTimer;

	/** @brief The open item use screen, or null. */
	UPROPERTY(Transient)
	TObjectPtr<UItemUseWidget> ItemUseScreen;
};
