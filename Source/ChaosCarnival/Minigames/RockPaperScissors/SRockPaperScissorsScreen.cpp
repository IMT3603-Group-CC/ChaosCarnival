#include "SRockPaperScissorsScreen.h"

#include "Minigames/RockPaperScissors/RockPaperScissorsPlayerComponent.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RockPaperScissorsScreen"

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

void SRockPaperScissorsScreen::Construct(const FArguments& InArgs)
{
	Component = InArgs._Component;

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Top)
	.Padding(0.f, 40.f)
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.8f))
		.Padding(24.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 28))
				.Text(LOCTEXT("Title", "Rock Paper Scissors"))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 18))
				.Text(this, &SRockPaperScissorsScreen::GetMatchText)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 4.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
				.Text(this, &SRockPaperScissorsScreen::GetScoreText)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 4.f, 0.f, 12.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 18))
				.Justification(ETextJustify::Center)
				.Text(this, &SRockPaperScissorsScreen::GetStatusText)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(SHorizontalBox)
				.Visibility(this, &SRockPaperScissorsScreen::GetButtonsVisibility)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(8.f)
				[
					MakeChoiceButton(ERockPaperScissorsChoice::Rock, LOCTEXT("Rock", "1  Rock"))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(8.f)
				[
					MakeChoiceButton(ERockPaperScissorsChoice::Paper, LOCTEXT("Paper", "2  Paper"))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(8.f)
				[
					MakeChoiceButton(ERockPaperScissorsChoice::Scissors, LOCTEXT("Scissors", "3  Scissors"))
				]
			]
		]
	];
}

/**
 * Picks with keys 1 (rock), 2 (paper) and 3 (scissors).
 */
FReply SRockPaperScissorsScreen::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	if (Key == EKeys::One || Key == EKeys::NumPadOne)
	{
		return Pick(ERockPaperScissorsChoice::Rock);
	}

	if (Key == EKeys::Two || Key == EKeys::NumPadTwo)
	{
		return Pick(ERockPaperScissorsChoice::Paper);
	}

	if (Key == EKeys::Three || Key == EKeys::NumPadThree)
	{
		return Pick(ERockPaperScissorsChoice::Scissors);
	}

	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

TSharedRef<SWidget> SRockPaperScissorsScreen::MakeChoiceButton(ERockPaperScissorsChoice Choice, const FText& Label)
{
	return SNew(SButton)
		.ContentPadding(FMargin(20.f, 12.f))
		.OnClicked(this, &SRockPaperScissorsScreen::Pick, Choice)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
			.Text(Label)
		];
}

/**
 * Sends the player's pick to the server.
 */
FReply SRockPaperScissorsScreen::Pick(ERockPaperScissorsChoice Choice)
{
	const FRockPaperScissorsView* View = GetView();
	if (View && View->bCanPick)
	{
		Component->SubmitChoice(Choice);
	}

	// Handled even if it isn't time to pick, so the key doesn't reach the game.
	return FReply::Handled();
}

const FRockPaperScissorsView* SRockPaperScissorsScreen::GetView() const
{
	return Component.IsValid() ? &Component->GetView() : nullptr;
}

FText SRockPaperScissorsScreen::GetMatchText() const
{
	const FRockPaperScissorsView* View = GetView();
	if (!View)
	{
		return FText::GetEmpty();
	}

	const FText Round = FText::AsNumber(View->BracketRound);

	if (View->OpponentName.IsEmpty())
	{
		return FText::Format(LOCTEXT("RoundOnly", "Round {0}"), Round);
	}

	return FText::Format(
		LOCTEXT("RoundMatch", "Round {0}: You vs {1}"),
		Round,
		FText::FromString(View->OpponentName)
	);
}

FText SRockPaperScissorsScreen::GetScoreText() const
{
	const FRockPaperScissorsView* View = GetView();
	if (!View || View->OpponentName.IsEmpty())
	{
		return FText::GetEmpty();
	}

	return FText::Format(
		LOCTEXT("Score", "{0} - {1}   (first to {2})"),
		FText::AsNumber(View->Wins),
		FText::AsNumber(View->OpponentWins),
		FText::AsNumber(View->ThrowsToWin)
	);
}

FText SRockPaperScissorsScreen::GetStatusText() const
{
	const FRockPaperScissorsView* View = GetView();
	if (!View)
	{
		return FText::GetEmpty();
	}

	if (View->Placement > 0)
	{
		return FText::Format(LOCTEXT("Placement", "You finished in place {0}!"), FText::AsNumber(View->Placement));
	}

	if (View->OpponentName.IsEmpty())
	{
		return LOCTEXT("Bye", "You have a bye this round.\nWaiting for the other matches...");
	}

	if (View->bCanPick)
	{
		return FText::Format(
			LOCTEXT("Pick", "Pick! {0}"),
			FText::AsNumber(FMath::CeilToInt(Component->GetPickTimeRemaining()))
		);
	}

	const bool bMatchDecided = View->Wins >= View->ThrowsToWin || View->OpponentWins >= View->ThrowsToWin;

	// The picks stay hidden until everyone has picked.
	if (!View->bShowingThrow && !bMatchDecided)
	{
		return LOCTEXT("Waiting", "Waiting...");
	}

	// The last throw: "You: Rock   Player 2: Scissors". A missed pick shows as "No pick".
	const FText OpponentName = FText::FromString(View->OpponentName);
	const FText Picks = FText::Format(
		LOCTEXT("Picks", "You: {0}   {1}: {2}"),
		ChoiceText(View->Choice),
		OpponentName,
		ChoiceText(View->OpponentChoice)
	);

	FText Result;
	if (View->Wins >= View->ThrowsToWin)
	{
		Result = LOCTEXT("WonMatch", "You won the match!");
	}
	else if (View->OpponentWins >= View->ThrowsToWin)
	{
		Result = FText::Format(LOCTEXT("LostMatch", "{0} won the match."), OpponentName);
	}
	else
	{
		const int32 Outcome = ARockPaperScissorsMinigame::CompareChoices(View->Choice, View->OpponentChoice);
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

EVisibility SRockPaperScissorsScreen::GetButtonsVisibility() const
{
	const FRockPaperScissorsView* View = GetView();
	return View && View->bCanPick ? EVisibility::Visible : EVisibility::Hidden;
}

#undef LOCTEXT_NAMESPACE
