#include "UI/Panels/PathDecision/PathDecisionPanelWidget.h"
#include "UI/Panels/PathDecision/PathOptionButtonWidget.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Components/PanelWidget.h"

void UPathDecisionPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (IsDesignTime())
	{
		return;
	}

	AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController();
	if (!PlayerController)
	{
		UE_LOG(LogTemp, Warning, TEXT("PathDecisionPanelWidget %s: owner is not a ChaosCarnivalPlayerController, no paths will show."),
			*GetName());
		return;
	}

	PlayerController->OnBoardPathsOffered.AddUniqueDynamic(this, &UPathDecisionPanelWidget::HandleBoardPathsOffered);
	PlayerController->OnBoardPathsCleared.AddUniqueDynamic(this, &UPathDecisionPanelWidget::HandleBoardPathsCleared);
	BoundController = PlayerController;

	// The offer can arrive before the HUD creates this panel.
	if (PlayerController->HasPendingBoardPaths())
	{
		HandleBoardPathsOffered(PlayerController->GetPendingBoardPaths());
	}
}

void UPathDecisionPanelWidget::NativeDestruct()
{
	if (AChaosCarnivalPlayerController* PlayerController = BoundController.Get())
	{
		PlayerController->OnBoardPathsOffered.RemoveDynamic(this, &UPathDecisionPanelWidget::HandleBoardPathsOffered);
		PlayerController->OnBoardPathsCleared.RemoveDynamic(this, &UPathDecisionPanelWidget::HandleBoardPathsCleared);
	}
	BoundController.Reset();

	ClearOptionButtons();

	Super::NativeDestruct();
}

void UPathDecisionPanelWidget::NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	Super::NativeOnTurnStateChanged(Phase, ActivePlayerIndex, RoundNumber);

	if (!IsPanelShown())
	{
		return;
	}

	const bool bStillChoosing = Phase == ETurnPhase::Moving
		&& ActivePlayerIndex != INDEX_NONE
		&& ActivePlayerIndex == GetLocalBoardPlayerIndex();
	if (bStillChoosing)
	{
		bTurnStateConfirmedChoice = true;
		return;
	}

	// The server normally ends the choice with ClientClearBoardPaths; this is the backup.
	if (bTurnStateConfirmedChoice)
	{
		CloseChoice();
	}
}

void UPathDecisionPanelWidget::HandleBoardPathsOffered(const TArray<FBoardPathOption>& Options)
{
	ClearOptionButtons();
	bChoiceSent = false;
	bTurnStateConfirmedChoice = GetTurnPhase() == ETurnPhase::Moving && IsLocalPlayersTurn();

	CreateOptionButtons(Options);
	ShowPanel();
	OnOptionsShown(Options);
}

void UPathDecisionPanelWidget::HandleBoardPathsCleared()
{
	CloseChoice();
}

void UPathDecisionPanelWidget::HandleOptionClicked(int32 ChoiceIndex)
{
	if (bChoiceSent)
	{
		return;
	}
	bChoiceSent = true;

	for (UPathOptionButtonWidget* Button : OptionButtons)
	{
		if (Button)
		{
			Button->SetIsEnabled(false);
		}
	}

	// ChooseBoardPath ignores an index that is no longer pending. It fires OnBoardPathsCleared,
	// which closes this panel straight away.
	if (AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController())
	{
		PlayerController->ChooseBoardPath(ChoiceIndex);
	}

	HidePanel();
}

void UPathDecisionPanelWidget::CreateOptionButtons(const TArray<FBoardPathOption>& Options)
{
	if (!OptionButtonClass)
	{
		if (!bWarnedMissingButtonClass)
		{
			bWarnedMissingButtonClass = true;
			UE_LOG(LogTemp, Warning, TEXT("PathDecisionPanelWidget: Option Button Class is not set on %s, no path buttons are created."),
				*GetClass()->GetName());
		}
		return;
	}

	if (!OptionContainer)
	{
		return;
	}

	// Options arrive sorted left to right.
	for (const FBoardPathOption& Option : Options)
	{
		UPathOptionButtonWidget* Button = CreateWidget<UPathOptionButtonWidget>(this, OptionButtonClass);
		if (!Button)
		{
			continue;
		}

		Button->SetOption(Option);
		Button->OnOptionClicked.AddUObject(this, &UPathDecisionPanelWidget::HandleOptionClicked);
		OptionContainer->AddChild(Button);
		OptionButtons.Add(Button);
	}
}

void UPathDecisionPanelWidget::ClearOptionButtons()
{
	// Also removes any preview buttons placed in the designer.
	if (OptionContainer)
	{
		OptionContainer->ClearChildren();
	}
	OptionButtons.Reset();
}

void UPathDecisionPanelWidget::CloseChoice()
{
	HidePanel();
	ClearOptionButtons();
	bTurnStateConfirmedChoice = false;
}
