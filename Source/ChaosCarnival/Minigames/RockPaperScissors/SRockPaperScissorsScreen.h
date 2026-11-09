#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Minigames/RockPaperScissors/RockPaperScissorsMinigame.h"

class URockPaperScissorsPlayerComponent;
struct FRockPaperScissorsView;

/**
 * The Rock Paper Scissors popup, shown on each player's own machine.
 *
 * Shows who they play, the score and the result of each throw, and lets them pick
 * with the buttons or keys 1 (rock), 2 (paper) and 3 (scissors).
 * Everything is read from the player's component every frame, so the popup never needs to be told about changes.
 */
class SRockPaperScissorsScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRockPaperScissorsScreen) {}
		/** The component that connects this player to the minigame. */
		SLATE_ARGUMENT(TWeakObjectPtr<URockPaperScissorsPlayerComponent>, Component)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Lets the popup receive keys 1-3. */
	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** Picks with keys 1 (rock), 2 (paper) and 3 (scissors). */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TSharedRef<SWidget> MakeChoiceButton(ERockPaperScissorsChoice Choice, const FText& Label);
	FReply Pick(ERockPaperScissorsChoice Choice);

	/** "Round 1: You vs Player 2" */
	FText GetMatchText() const;

	/** "1 - 0" */
	FText GetScoreText() const;

	/** What is happening for the player right now, e.g. "Pick! 4" or the result of the last throw. */
	FText GetStatusText() const;

	/** The buttons are only shown while the player has to pick. */
	EVisibility GetButtonsVisibility() const;

	/** The player's current view, or nullptr once the minigame is over. */
	const FRockPaperScissorsView* GetView() const;

	TWeakObjectPtr<URockPaperScissorsPlayerComponent> Component;
};
