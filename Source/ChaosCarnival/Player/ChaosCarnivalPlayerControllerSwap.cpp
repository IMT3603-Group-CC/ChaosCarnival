#include "Player/ChaosCarnivalPlayerController.h"
#include "TurnSystem/TurnManager.h"
#include "UI/SwapPlayerWidget.h"
#include "Engine/LocalPlayer.h"

void AChaosCarnivalPlayerController::ClientShowSwapPlayers_Implementation(const TArray<FText>& Names, int32 OfferedRound)
{
	HideSwapPrompt();
	const ULocalPlayer* Local = GetLocalPlayer();
	if (Names.IsEmpty() || !Local || !Local->ViewportClient) return;

	auto* Prompt = CreateWidget<USwapPlayerWidget>(this);
	if (!Prompt) return;
	UButton* FirstButton = Prompt->SetChoices(*this, Names, OfferedRound);
	if (!FirstButton || !Prompt->AddToPlayerScreen(50)) return;

	SwapPrompt = Prompt;
	AddUIInputRequest(SwapPrompt);
	FirstButton->SetUserFocus(this);
}

void AChaosCarnivalPlayerController::HideSwapPrompt()
{
	if (!SwapPrompt) return;
	SwapPrompt->RemoveFromParent();
	RemoveUIInputRequest(SwapPrompt);
	SwapPrompt = nullptr;
}

void AChaosCarnivalPlayerController::ServerChooseSwapPlayer_Implementation(int32 TargetIndex, int32 OfferedRound)
{
	if (ATurnManager* Manager = FindTurnManager())
	{
		Manager->ChooseSwapPlayer(this, TargetIndex, OfferedRound);
	}
}
