#include "RockPaperScissorsWidget.h"

#include "Minigames/RockPaperScissors/RockPaperScissorsPlayerComponent.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"

#define LOCTEXT_NAMESPACE "RockPaperScissorsWidget"

namespace
{
	FText ChoiceText(ERockPaperScissorsChoice Choice)
	{
		if (Choice == ERockPaperScissorsChoice::None)
		{
			return LOCTEXT("NoPick", "No pick");
		}

		return UEnum::GetDisplayValueAsText(Choice);
	}
}

/**
 * Connects the popup to the player's component.
 * @param InComponent The player's Rock Paper Scissors component
 */
void URockPaperScissorsWidget::SetComponent(URockPaperScissorsPlayerComponent* InComponent)
{
	Component = InComponent;
}

/**
 * Connects the buttons and lets the popup receive keys 1-3.
 */
void URockPaperScissorsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetIsFocusable(true);

	RockButton->OnClicked.AddDynamic(this, &URockPaperScissorsWidget::HandleRockClicked);
	PaperButton->OnClicked.AddDynamic(this, &URockPaperScissorsWidget::HandlePaperClicked);
	ScissorsButton->OnClicked.AddDynamic(this, &URockPaperScissorsWidget::HandleScissorsClicked);
}

/**
 * Updates the texts and buttons from the player's current view.
 */
void URockPaperScissorsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const URockPaperScissorsPlayerComponent* CurrentComponent = Component.Get();
	if (!CurrentComponent)
	{
		return;
	}

	const FRockPaperScissorsView& View = CurrentComponent->GetView();
	MatchText->SetText(GetMatchText(View));
	ScoreText->SetText(GetScoreText(View));
	StatusText->SetText(GetStatusText(View));
	SetButtonsVisible(View.bCanPick);
}

/**
 * Picks with keys 1 (rock), 2 (paper) and 3 (scissors).
 */
FReply URockPaperScissorsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	if (Key == EKeys::One || Key == EKeys::NumPadOne)
	{
		Pick(ERockPaperScissorsChoice::Rock);
		return FReply::Handled();
	}

	if (Key == EKeys::Two || Key == EKeys::NumPadTwo)
	{
		Pick(ERockPaperScissorsChoice::Paper);
		return FReply::Handled();
	}

	if (Key == EKeys::Three || Key == EKeys::NumPadThree)
	{
		Pick(ERockPaperScissorsChoice::Scissors);
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void URockPaperScissorsWidget::HandleRockClicked()
{
	Pick(ERockPaperScissorsChoice::Rock);
}

void URockPaperScissorsWidget::HandlePaperClicked()
{
	Pick(ERockPaperScissorsChoice::Paper);
}

void URockPaperScissorsWidget::HandleScissorsClicked()
{
	Pick(ERockPaperScissorsChoice::Scissors);
}

/**
 * Sends the pick to the server, if it is time to pick.
 */
void URockPaperScissorsWidget::Pick(ERockPaperScissorsChoice Choice)
{
	URockPaperScissorsPlayerComponent* CurrentComponent = Component.Get();
	if (CurrentComponent && CurrentComponent->GetView().bCanPick)
	{
		CurrentComponent->SubmitChoice(Choice);
	}
}

FText URockPaperScissorsWidget::GetMatchText(const FRockPaperScissorsView& View) const
{
	const FText Round = FText::AsNumber(View.BracketRound);

	if (View.OpponentName.IsEmpty())
	{
		return FText::Format(LOCTEXT("RoundOnly", "Round {0}"), Round);
	}

	return FText::Format(
		LOCTEXT("RoundMatch", "Round {0}: You vs {1}"),
		Round,
		FText::FromString(View.OpponentName)
	);
}

FText URockPaperScissorsWidget::GetScoreText(const FRockPaperScissorsView& View) const
{
	if (View.OpponentName.IsEmpty())
	{
		return FText::GetEmpty();
	}

	return FText::Format(
		LOCTEXT("Score", "{0} - {1}   (first to {2})"),
		FText::AsNumber(View.Wins),
		FText::AsNumber(View.OpponentWins),
		FText::AsNumber(View.ThrowsToWin)
	);
}

FText URockPaperScissorsWidget::GetStatusText(const FRockPaperScissorsView& View) const
{
	if (View.Placement > 0)
	{
		return FText::Format(LOCTEXT("Placement", "You finished in place {0}!"), FText::AsNumber(View.Placement));
	}

	if (View.OpponentName.IsEmpty())
	{
		return LOCTEXT("Bye", "You have a bye this round.\nWaiting for the other matches...");
	}

	if (View.bCanPick)
	{
		const URockPaperScissorsPlayerComponent* CurrentComponent = Component.Get();
		const float TimeRemaining = CurrentComponent ? CurrentComponent->GetPickTimeRemaining() : 0.f;

		return FText::Format(LOCTEXT("Pick", "Pick! {0}"), FText::AsNumber(FMath::CeilToInt(TimeRemaining)));
	}

	const bool bMatchDecided = View.Wins >= View.ThrowsToWin || View.OpponentWins >= View.ThrowsToWin;

	// The picks stay hidden until everyone has picked.
	if (!View.bShowingThrow && !bMatchDecided)
	{
		return LOCTEXT("Waiting", "Waiting...");
	}

	// The last throw: "You: Rock   Player 2: Scissors". A missed pick shows as "No pick".
	const FText OpponentName = FText::FromString(View.OpponentName);
	const FText Picks = FText::Format(
		LOCTEXT("Picks", "You: {0}   {1}: {2}"),
		ChoiceText(View.Choice),
		OpponentName,
		ChoiceText(View.OpponentChoice)
	);

	FText Result;
	if (View.Wins >= View.ThrowsToWin)
	{
		Result = LOCTEXT("WonMatch", "You won the match!");
	}
	else if (View.OpponentWins >= View.ThrowsToWin)
	{
		Result = FText::Format(LOCTEXT("LostMatch", "{0} won the match."), OpponentName);
	}
	else
	{
		const int32 Outcome = ARockPaperScissorsMinigame::CompareChoices(View.Choice, View.OpponentChoice);
		if (Outcome > 0)
		{
			Result = LOCTEXT("WonThrow", "You win the throw!");
		}
		else if (Outcome < 0)
		{
			Result = FText::Format(LOCTEXT("LostThrow", "{0} wins the throw."), OpponentName);
		}
		else
		{
			Result = LOCTEXT("Draw", "Draw, throw again!");
		}
	}

	return FText::Format(LOCTEXT("PicksAndResult", "{0}\n{1}"), Picks, Result);
}

/**
 * Shows the buttons only while the player has to pick. Hidden buttons keep their space, so the popup doesn't jump.
 */
void URockPaperScissorsWidget::SetButtonsVisible(bool bVisible)
{
	const ESlateVisibility ButtonVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Hidden;

	if (ChoiceButtons)
	{
		ChoiceButtons->SetVisibility(ButtonVisibility);
		return;
	}

	RockButton->SetVisibility(ButtonVisibility);
	PaperButton->SetVisibility(ButtonVisibility);
	ScissorsButton->SetVisibility(ButtonVisibility);
}

#undef LOCTEXT_NAMESPACE
