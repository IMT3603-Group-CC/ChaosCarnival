#include "MatchResultsScreen.h"

#include "TurnSystem/TurnManager.h"
#include "Results/MatchWinnerLibrary.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MatchResultsScreen"

namespace
{
	// Draw above other viewport UI, such as the slot machine prompt (100).
	constexpr int32 ResultsZOrder = 200;
}

AMatchResultsScreen::AMatchResultsScreen()
{
	PrimaryActorTick.bCanEverTick = false;
}

/**
 * Finds the TurnManager and shows the results when it ends the game.
 */
void AMatchResultsScreen::BeginPlay()
{
	Super::BeginPlay();

	if (!TurnManager)
	{
		TurnManager = Cast<ATurnManager>(
			UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass())
		);
	}

	if (!TurnManager)
	{
		UE_LOG(LogTemp, Error, TEXT("MatchResultsScreen: No TurnManager in the level, results will not be shown."));
		return;
	}

	TurnManager->OnGameOver.AddDynamic(this, &AMatchResultsScreen::HandleGameOver);

	// The game may already be over if this actor started after the TurnManager.
	if (TurnManager->isGameOver())
	{
		ShowResults();
	}
}

void AMatchResultsScreen::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideResults();
	Super::EndPlay(EndPlayReason);
}

void AMatchResultsScreen::HandleGameOver()
{
	ShowResults();
}

/**
 * Shows the results on top of the board.
 */
void AMatchResultsScreen::ShowResults()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	HideResults();

	const FText ResultText = GetResultText();

	ResultsWidget = SNew(SBox)
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.8f))
		.Padding(32.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 12.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 32))
				.Text(LOCTEXT("Title", "Match Over"))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 20))
				.Justification(ETextJustify::Center)
				.Text(ResultText)
			]
		]
	];

	Viewport->AddViewportWidgetContent(ResultsWidget.ToSharedRef(), ResultsZOrder);

	UE_LOG(LogTemp, Warning, TEXT("Match results: %s"), *ResultText.ToString().Replace(TEXT("\n"), TEXT(" - ")));
}

void AMatchResultsScreen::HideResults()
{
	if (!ResultsWidget.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(ResultsWidget.ToSharedRef());
	}

	ResultsWidget.Reset();
}

/**
 * @return Who won and how, for example "Player 2 wins! Last player standing".
 */
FText AMatchResultsScreen::GetResultText() const
{
	if (!TurnManager)
	{
		return FText::GetEmpty();
	}

	const int32 Winner = TurnManager->GetLastPlayerStanding();
	if (Winner != INDEX_NONE)
	{
		return FText::Format(
			LOCTEXT("LastPlayerStanding", "Player {0} wins!\nLast player standing"),
			FText::AsNumber(Winner + 1)
		);
	}

	// The round limit was reached, so the player with the most Joker Cards wins.
	const TArray<AChaosCarnivalPlayerState*> Leaders = UMatchWinnerLibrary::GetPlayersWithMostJokerCards(this);
	if (Leaders.IsEmpty())
	{
		// No Chaos Carnival players to compare, for example when the level doesn't use the Chaos Carnival GameMode.
		return FText::Format(
			LOCTEXT("RoundLimit", "All {0} rounds played"),
			FText::AsNumber(TurnManager->GetRoundNumber())
		);
	}

	const FText JokerCards = FText::AsNumber(Leaders[0]->GetJokerCardComponent()->GetJokerCards());

	// A single leader, or a tie decided by the tie-break rule.
	if (const AChaosCarnivalPlayerState* JokerCardWinner = UMatchWinnerLibrary::GetJokerCardWinner(this))
	{
		return FText::Format(
			LOCTEXT("JokerCardWinner", "{0} wins!\nMost Joker Cards ({1})"),
			FText::FromString(JokerCardWinner->GetPlayerName()),
			JokerCards
		);
	}

	// Tied, and there is no tie-break rule yet, so the match ends in a tie.
	TArray<FString> Names;
	for (const AChaosCarnivalPlayerState* Leader : Leaders)
	{
		Names.Add(Leader->GetPlayerName());
	}

	return FText::Format(
		LOCTEXT("JokerCardTie", "It's a tie!\n{0} have {1} Joker Cards each"),
		FText::FromString(FString::Join(Names, TEXT(", "))),
		JokerCards
	);
}

#undef LOCTEXT_NAMESPACE
