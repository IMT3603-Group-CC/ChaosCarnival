#pragma once

#include "CoreMinimal.h"
#include "UI/Panels/HudPanelWidget.h"
#include "TurnSystem/SlotChoiceTypes.h"
#include "SlotChoicePanelWidget.generated.h"

class AChaosCarnivalPlayerController;
class UPanelWidget;
class USlotChoiceButtonWidget;
class UTextBlock;

/**
 * @brief Shows the rolled values after the local player's spin, one button per reel, and sends the clicked
 * value to the server. Only the spinning player sees it.
 *
 * Make a Widget Blueprint with this class as parent (WBP_SlotChoicePanel) that contains a panel
 * (e.g. a Horizontal Box) named "OptionContainer", and set Option Button Class to WBP_SlotChoiceButton.
 * Optionally add a Text Block named "NextShopText" to show how many tiles away the next shop is.
 * Register it as Slot Choice Panel Class in Project Settings > Game > Chaos Carnival > HUD | Panels.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API USlotChoicePanelWidget : public UHudPanelWidget
{
	GENERATED_BODY()

protected:
	/** @brief Listens for slot value offers on the owning PlayerController and shows an offer that arrived first. */
	virtual void NativeConstruct() override;

	/** @brief Stops listening and removes the buttons. */
	virtual void NativeDestruct() override;

	/** @brief Hides the panel once the turn state shows the choice is over (not this player's turn, or not WaitingForSlotResult). */
	virtual void NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber) override;

	/**
	 * @brief Called after the buttons were created and the panel was shown.
	 * @param Options The values, one per reel, left to right.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="Slot Choice")
	void OnOptionsShown(const TArray<FSlotChoiceOption>& Options);

	/** @brief Panel the buttons are added to, in reel order. Must be named "OptionContainer". Its children are managed by code. */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Slot Choice")
	TObjectPtr<UPanelWidget> OptionContainer;

	/**
	 * @brief Optional. Set to "Next shop: 3 tiles" (AChaosCarnivalPlayerController::GetTilesToNextShopText)
	 * each time values are offered, so the player can aim for the shop. Must be named "NextShopText".
	 */
	UPROPERTY(meta=(BindWidgetOptional), BlueprintReadOnly, Category="Slot Choice")
	TObjectPtr<UTextBlock> NextShopText;

	/** @brief Button created for each value (WBP_SlotChoiceButton). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Slot Choice")
	TSubclassOf<USlotChoiceButtonWidget> OptionButtonClass;

private:
	/** @brief Bound to AChaosCarnivalPlayerController::OnSlotChoicesOffered. */
	UFUNCTION()
	void HandleSlotChoicesOffered(const TArray<FSlotChoiceOption>& Options);

	/** @brief Bound to AChaosCarnivalPlayerController::OnSlotChoicesCleared. */
	UFUNCTION()
	void HandleSlotChoicesCleared();

	void RefreshMapVisibility();

	/** @brief Sends the choice once, then hides the panel. */
	void HandleOptionClicked(int32 ReelIndex);

	/** @brief Creates one button per option in OptionContainer. */
	void CreateOptionButtons(const TArray<FSlotChoiceOption>& Options);

	/** @brief Removes all buttons from OptionContainer. */
	void ClearOptionButtons();

	/** @brief Hides the panel and forgets the current offer. */
	void CloseChoice();

	/** @brief The buttons of the current offer, in reel order. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USlotChoiceButtonWidget>> OptionButtons;

	/** @brief The PlayerController whose offers this panel shows. */
	TWeakObjectPtr<AChaosCarnivalPlayerController> BoundController;

	/** @brief True once a button was clicked for the current offer. */
	bool bChoiceSent = false;

	/**
	 * @brief True once the replicated turn state has shown this player in WaitingForSlotResult during the current offer.
	 * Only after that does a different turn state close the panel, so a turn state update that arrives
	 * later than the offer (they travel separately) cannot close a fresh offer.
	 */
	bool bTurnStateConfirmedChoice = false;

	bool bWarnedMissingButtonClass = false;
};
