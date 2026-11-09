#include "SRockPaperScissorsScreen.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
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
		return UEnum::GetDisplayValueAsText(Choice);
	}

	FText NameText(const AChaosCarnivalPlayerState* Player)
	{
		return FText::FromString(Player ? Player->GetPlayerName() : TEXT("Unknown"));
	}
}

void SRockPaperScissorsScreen::Construct(const FArguments& InArgs)
{
	Minigame = InArgs._Minigame;
	Player = InArgs._Player;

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
 * Sends the player's pick to the minigame.
 */
FReply SRockPaperScissorsScreen::Pick(ERockPaperScissorsChoice Choice)
{
	if (IsReady())
	{
		Minigame->SubmitChoice(Player.Get(), Choice);
	}

	// Handled even if the pick was too late, so the key doesn't reach the game.
	return FReply::Handled();
}

FText SRockPaperScissorsScreen::GetMatchText() const
{
	if (!IsReady())
	{
		return FText::GetEmpty();
	}

	const FText Round = FText::AsNumber(Minigame->GetBracketRound());
	const AChaosCarnivalPlayerState* Opponent = Minigame->GetOpponent(Player.Get());

	if (!Opponent)
	{
		return FText::Format(LOCTEXT("RoundOnly", "Round {0}"), Round);
	}

	return FText::Format(LOCTEXT("RoundMatch", "Round {0}: You vs {1}"), Round, NameText(Opponent));
}

FText SRockPaperScissorsScreen::GetScoreText() const
{
	if (!IsReady() || !Minigame->GetOpponent(Player.Get()))
	{
		return FText::GetEmpty();
	}

	int32 Wins = 0;
	int32 OpponentWins = 0;
	Minigame->GetMatchScore(Player.Get(), Wins, OpponentWins);

	return FText::Format(
		LOCTEXT("Score", "{0} - {1}   (first to {2})"),
		FText::AsNumber(Wins),
		FText::AsNumber(OpponentWins),
		FText::AsNumber(Minigame->GetThrowsToWin())
	);
}

FText SRockPaperScissorsScreen::GetStatusText() const
{
	if (!IsReady())
	{
		return FText::GetEmpty();
	}

	const int32 Placement = Minigame->GetPlacement(Player.Get());
	if (Placement > 0)
	{
		return FText::Format(LOCTEXT("Placement", "You finished in place {0}!"), FText::AsNumber(Placement));
	}

	const AChaosCarnivalPlayerState* Opponent = Minigame->GetOpponent(Player.Get());
	if (!Opponent)
	{
		return LOCTEXT("Bye", "You have a bye this round.\nWaiting for the other matches...");
	}

	if (Minigame->IsWaitingForChoice(Player.Get()))
	{
		return FText::Format(
			LOCTEXT("Pick", "Pick! {0}"),
			FText::AsNumber(FMath::CeilToInt(Minigame->GetPickTimeRemaining()))
		);
	}

	// The last throw: "You: Rock   Player 2: Scissors"
	ERockPaperScissorsChoice Choice = ERockPaperScissorsChoice::None;
	ERockPaperScissorsChoice OpponentChoice = ERockPaperScissorsChoice::None;
	Minigame->GetLastThrow(Player.Get(), Choice, OpponentChoice);

	if (Choice == ERockPaperScissorsChoice::None || OpponentChoice == ERockPaperScissorsChoice::None)
	{
		return LOCTEXT("Waiting", "Waiting...");
	}

	const FText Picks = FText::Format(
		LOCTEXT("Picks", "You: {0}   {1}: {2}"),
		ChoiceText(Choice),
		NameText(Opponent),
		ChoiceText(OpponentChoice)
	);

	int32 Wins = 0;
	int32 OpponentWins = 0;
	Minigame->GetMatchScore(Player.Get(), Wins, OpponentWins);

	FText Result;
	if (Wins >= Minigame->GetThrowsToWin())
	{
		Result = LOCTEXT("WonMatch", "You won the match!");
	}
	else if (OpponentWins >= Minigame->GetThrowsToWin())
	{
		Result = FText::Format(LOCTEXT("LostMatch", "{0} won the match."), NameText(Opponent));
	}
	else
	{
		const int32 Outcome = ARockPaperScissorsMinigame::CompareChoices(Choice, OpponentChoice);
		if (Outcome > 0)
		{
			Result = LOCTEXT("WonThrow", "You win the throw!");
		}
		else if (Outcome < 0)
		{
			Result = FText::Format(LOCTEXT("LostThrow", "{0} wins the throw."), NameText(Opponent));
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
	return IsReady() && Minigame->IsWaitingForChoice(Player.Get())
		? EVisibility::Visible
		: EVisibility::Hidden;
}

#undef LOCTEXT_NAMESPACE
