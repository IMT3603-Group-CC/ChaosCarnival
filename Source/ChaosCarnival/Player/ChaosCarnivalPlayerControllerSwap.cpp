#include "Player/ChaosCarnivalPlayerController.h"
#include "TurnSystem/TurnManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void AChaosCarnivalPlayerController::ClientShowSwapPlayers_Implementation(const TArray<FText>& Names, int32 OfferedRound)
{
	HideSwapPrompt();
	ULocalPlayer* Local = GetLocalPlayer();
	if (Names.IsEmpty() || !Local || !Local->ViewportClient) return;

	const TSharedRef<SVerticalBox> Choices = SNew(SVerticalBox);
	Choices->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
	[
		SNew(STextBlock)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
		.Text(NSLOCTEXT("Board", "SwapPositions", "Who do you want to swap places with?"))
	];
	TSharedPtr<SButton> FirstButton;
	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		if (Names[Index].IsEmpty()) continue;
		TSharedPtr<SButton> Button;
		Choices->AddSlot().AutoHeight().Padding(0, 3)
		[
			SAssignNew(Button, SButton)
			.HAlign(HAlign_Center)
			.ContentPadding(FMargin(18, 9))
			.Text(Names[Index])
			.OnClicked(FOnClicked::CreateWeakLambda(this, [this, Index, OfferedRound]()
			{
				ServerChooseSwapPlayer(Index, OfferedRound);
				return FReply::Handled();
			}))
		];
		if (!FirstButton) FirstButton = Button;
	}

	SwapPrompt = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.018f, 0.085f, 0.08f, 0.96f))
		.Padding(22)
		[ Choices ]
	];
	Local->ViewportClient->AddViewportWidgetForPlayer(Local, SwapPrompt.ToSharedRef(), 50);
	AddUIInputRequest(this);
	if (const auto User = Local->GetSlateUser(); User && FirstButton)
	{
		FSlateApplication::Get().SetUserFocus(User->GetUserIndex(), FirstButton);
	}
}

void AChaosCarnivalPlayerController::HideSwapPrompt()
{
	if (!SwapPrompt) return;
	if (ULocalPlayer* Local = GetLocalPlayer(); Local && Local->ViewportClient)
	{
		Local->ViewportClient->RemoveViewportWidgetForPlayer(Local, SwapPrompt.ToSharedRef());
	}
	SwapPrompt.Reset();
	RemoveUIInputRequest(this);
}

void AChaosCarnivalPlayerController::ServerChooseSwapPlayer_Implementation(int32 TargetIndex, int32 OfferedRound)
{
	if (ATurnManager* Manager = FindTurnManager())
	{
		Manager->ChooseSwapPlayer(this, TargetIndex, OfferedRound);
	}
}
