#pragma once

#include "CoreMinimal.h"
#include "UI/Panels/HudPanelWidget.h"
#include "TurnSystem/BoardPathTypes.h"
#include "PathDecisionPanelWidget.generated.h"

class AChaosCarnivalPlayerController;
class UPanelWidget;
class UPathOptionButtonWidget;

/**
 * @brief Shows one button per path when the local player reaches a fork, sorted left to right,
 * and sends the clicked path to the server. Keys 1-9 keep working as a fallback.
 *
 * Make a Widget Blueprint with this class as parent (WBP_PathDecisionPanel) that contains a panel
 * (e.g. a Horizontal Box) named "OptionContainer", and set Option Button Class to WBP_PathOptionButton.
 * Register it as Path Decision Panel Class in Project Settings > Game > Chaos Carnival > HUD | Panels.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UPathDecisionPanelWidget : public UHudPanelWidget
{
	GENERATED_BODY()

protected:
	/** @brief Listens for path offers on the owning PlayerController and shows an offer that arrived first. */
	virtual void NativeConstruct() override;

	/** @brief Stops listening and removes the buttons. */
	virtual void NativeDestruct() override;

	/** @brief Hides the panel once the turn state shows the choice is over (not this player's turn, or not Moving). */
	virtual void NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber) override;

	/**
	 * @brief Called after the buttons were created and the panel was shown.
	 * @param Options The paths, sorted left to right.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="Path Decision")
	void OnOptionsShown(const TArray<FBoardPathOption>& Options);

	/** @brief Panel the buttons are added to, left to right. Must be named "OptionContainer". Its children are managed by code. */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Path Decision")
	TObjectPtr<UPanelWidget> OptionContainer;

	/** @brief Button created for each path (WBP_PathOptionButton). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Path Decision")
	TSubclassOf<UPathOptionButtonWidget> OptionButtonClass;

private:
	/** @brief Bound to AChaosCarnivalPlayerController::OnBoardPathsOffered. */
	UFUNCTION()
	void HandleBoardPathsOffered(const TArray<FBoardPathOption>& Options);

	/** @brief Bound to AChaosCarnivalPlayerController::OnBoardPathsCleared. */
	UFUNCTION()
	void HandleBoardPathsCleared();

	/** @brief Sends the choice once, then hides the panel. */
	void HandleOptionClicked(int32 ChoiceIndex);

	/** @brief Creates one button per option in OptionContainer. */
	void CreateOptionButtons(const TArray<FBoardPathOption>& Options);

	/** @brief Removes all buttons from OptionContainer. */
	void ClearOptionButtons();

	/** @brief Hides the panel and forgets the current offer. */
	void CloseChoice();

	/** @brief The buttons of the current offer, left to right. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPathOptionButtonWidget>> OptionButtons;

	/** @brief The PlayerController whose offers this panel shows. */
	TWeakObjectPtr<AChaosCarnivalPlayerController> BoundController;

	/** @brief True once a button was clicked for the current offer. */
	bool bChoiceSent = false;

	/**
	 * @brief True once the replicated turn state has shown this player in the Moving phase during the current offer.
	 * Only after that does a different turn state close the panel, so a turn state update that arrives
	 * later than the offer (they travel separately) cannot close a fresh offer.
	 */
	bool bTurnStateConfirmedChoice = false;

	bool bWarnedMissingButtonClass = false;
};
