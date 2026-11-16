#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Minigames/RockPaperScissors/RockPaperScissorsMinigame.h"
#include "RockPaperScissorsWidget.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;
class URockPaperScissorsPlayerComponent;
struct FRockPaperScissorsView;

/**
 * The Rock Paper Scissors popup, shown on each player's own machine.
 *
 * Make a Widget Blueprint child of this class (WBP_RockPaperScissors) and add widgets with the names below.
 * The layout and look are up to the Widget Blueprint. This class fills in the texts every frame from the
 * player's view, and sends their pick when they click a button or press 1 (rock), 2 (paper) or 3 (scissors).
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API URockPaperScissorsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Connects the popup to the player's component, which holds what the player sees. Call right after creating it.
	 *
	 * @param InComponent The player's Rock Paper Scissors component
	 */
	void SetComponent(URockPaperScissorsPlayerComponent* InComponent);

protected:
	/** Connects the buttons and lets the popup receive keys. */
	virtual void NativeOnInitialized() override;

	/** Updates the texts and buttons. */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Picks with keys 1 (rock), 2 (paper) and 3 (scissors). */
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** "Round 1: You vs Player 2" */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> MatchText;

	/** "1 - 0   (first to 2)" */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ScoreText;

	/** "Pick! 30", the result of the last throw, or the player's final place. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> RockButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> PaperButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ScissorsButton;

	/** Optional: the panel holding the three buttons, hidden while it isn't time to pick. Without it, the buttons are hidden one by one. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> ChoiceButtons;

private:
	UFUNCTION()
	void HandleRockClicked();

	UFUNCTION()
	void HandlePaperClicked();

	UFUNCTION()
	void HandleScissorsClicked();

	/** Sends the pick to the server, if it is time to pick. */
	void Pick(ERockPaperScissorsChoice Choice);

	/** "Round 1: You vs Player 2" */
	FText GetMatchText(const FRockPaperScissorsView& View) const;

	/** "1 - 0   (first to 2)" */
	FText GetScoreText(const FRockPaperScissorsView& View) const;

	/** What is happening for the player right now. */
	FText GetStatusText(const FRockPaperScissorsView& View) const;

	/** Shows the buttons only while the player has to pick. */
	void SetButtonsVisible(bool bVisible);

	TWeakObjectPtr<URockPaperScissorsPlayerComponent> Component;
};
