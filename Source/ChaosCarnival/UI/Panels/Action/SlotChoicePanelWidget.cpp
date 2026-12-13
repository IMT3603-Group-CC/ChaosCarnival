#include "UI/Panels/Action/SlotChoicePanelWidget.h"
#include "UI/Panels/Action/SlotChoiceButtonWidget.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"

void USlotChoicePanelWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (IsDesignTime())
	{
		return;
	}

	AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController();
	if (!PlayerController)
	{
		UE_LOG(LogTemp, Warning, TEXT("SlotChoicePanelWidget %s: owner is not a ChaosCarnivalPlayerController, no slot values will show."),
			*GetName());
		return;
	}

	PlayerController->OnSlotChoicesOffered.AddUniqueDynamic(this, &USlotChoicePanelWidget::HandleSlotChoicesOffered);
	PlayerController->OnSlotChoicesCleared.AddUniqueDynamic(this, &USlotChoicePanelWidget::HandleSlotChoicesCleared);
	PlayerController->OnMapViewChanged.AddUObject(this, &USlotChoicePanelWidget::RefreshMapVisibility);
	BoundController = PlayerController;

	// The offer can arrive before the HUD creates this panel.
	if (PlayerController->HasPendingSlotChoices())
	{
		HandleSlotChoicesOffered(PlayerController->GetPendingSlotChoices());
	}
}

void USlotChoicePanelWidget::NativeDestruct()
{
	if (AChaosCarnivalPlayerController* PlayerController = BoundController.Get())
	{
		PlayerController->OnSlotChoicesOffered.RemoveDynamic(this, &USlotChoicePanelWidget::HandleSlotChoicesOffered);
		PlayerController->OnSlotChoicesCleared.RemoveDynamic(this, &USlotChoicePanelWidget::HandleSlotChoicesCleared);
		PlayerController->OnMapViewChanged.RemoveAll(this);
	}
	BoundController.Reset();

	ClearOptionButtons();

	Super::NativeDestruct();
}

void USlotChoicePanelWidget::NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	Super::NativeOnTurnStateChanged(Phase, ActivePlayerIndex, RoundNumber);

	if (!IsPanelShown())
	{
		return;
	}

	const bool bStillChoosing = Phase == ETurnPhase::WaitingForSlotResult
		&& ActivePlayerIndex != INDEX_NONE
		&& ActivePlayerIndex == GetLocalBoardPlayerIndex();
	if (bStillChoosing)
	{
		bTurnStateConfirmedChoice = true;
		return;
	}

	// The server normally ends the choice with ClientClearSlotChoices; this is the backup.
	if (bTurnStateConfirmedChoice)
	{
		CloseChoice();
	}
}

void USlotChoicePanelWidget::HandleSlotChoicesOffered(const TArray<FSlotChoiceOption>& Options)
{
	ClearOptionButtons();
	bChoiceSent = false;
	bTurnStateConfirmedChoice = GetTurnPhase() == ETurnPhase::WaitingForSlotResult && IsLocalPlayersTurn();

	CreateOptionButtons(Options);
	if (NextShopText)
	{
		const AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController();
		NextShopText->SetText(PlayerController ? PlayerController->GetTilesToNextShopText() : FText::GetEmpty());
	}
	ShowPanel();
	RefreshMapVisibility();
	OnOptionsShown(Options);
}

void USlotChoicePanelWidget::RefreshMapVisibility()
{
	// Keep the offer active so turn changes can still dismiss it while the map is open.
	if (IsPanelShown() && BoundController.IsValid())
	{
		SetVisibility(BoundController->IsShowingMap() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void USlotChoicePanelWidget::HandleSlotChoicesCleared()
{
	CloseChoice();
}

void USlotChoicePanelWidget::HandleOptionClicked(int32 ReelIndex)
{
	if (bChoiceSent)
	{
		return;
	}
	bChoiceSent = true;

	for (USlotChoiceButtonWidget* Button : OptionButtons)
	{
		if (Button)
		{
			Button->SetIsEnabled(false);
		}
	}

	// ChooseSlotValue ignores a reel that is no longer pending. It fires OnSlotChoicesCleared,
	// which closes this panel straight away.
	if (AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController())
	{
		PlayerController->ChooseSlotValue(ReelIndex);
	}

	HidePanel();
}

void USlotChoicePanelWidget::CreateOptionButtons(const TArray<FSlotChoiceOption>& Options)
{
	if (!OptionButtonClass)
	{
		if (!bWarnedMissingButtonClass)
		{
			bWarnedMissingButtonClass = true;
			UE_LOG(LogTemp, Warning, TEXT("SlotChoicePanelWidget: Option Button Class is not set on %s, no value buttons are created."),
				*GetClass()->GetName());
		}
		return;
	}

	if (!OptionContainer)
	{
		return;
	}

	for (const FSlotChoiceOption& Option : Options)
	{
		USlotChoiceButtonWidget* Button = CreateWidget<USlotChoiceButtonWidget>(this, OptionButtonClass);
		if (!Button)
		{
			continue;
		}

		Button->SetOption(Option);
		Button->OnOptionClicked.AddUObject(this, &USlotChoicePanelWidget::HandleOptionClicked);
		OptionContainer->AddChild(Button);
		OptionButtons.Add(Button);
	}
}

void USlotChoicePanelWidget::ClearOptionButtons()
{
	// Also removes any preview buttons placed in the designer.
	if (OptionContainer)
	{
		OptionContainer->ClearChildren();
	}
	OptionButtons.Reset();
}

void USlotChoicePanelWidget::CloseChoice()
{
	HidePanel();
	ClearOptionButtons();
	bTurnStateConfirmedChoice = false;
}
