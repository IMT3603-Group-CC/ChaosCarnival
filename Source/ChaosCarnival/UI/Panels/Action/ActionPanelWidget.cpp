#include "UI/Panels/Action/ActionPanelWidget.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "UI/ItemUse/ItemUseWidget.h"
#include "Inventory/InventoryComponent.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "ActionPanel"

void UActionPanelWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (SkipItemButton)
	{
		SkipItemButton->OnClicked.AddUniqueDynamic(this, &UActionPanelWidget::HandleSkipItemClicked);
	}
	if (UseItemButton)
	{
		UseItemButton->OnClicked.AddUniqueDynamic(this, &UActionPanelWidget::HandleUseItemClicked);
	}
	if (SpinButton)
	{
		SpinButton->OnClicked.AddUniqueDynamic(this, &UActionPanelWidget::HandleSpinClicked);
	}
	if (EndTurnButton)
	{
		EndTurnButton->OnClicked.AddUniqueDynamic(this, &UActionPanelWidget::HandleEndTurnClicked);
	}
}

void UActionPanelWidget::NativeDestruct()
{
	CloseItemUseScreen();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RequestTimeoutTimer);
	}
	Super::NativeDestruct();
}

void UActionPanelWidget::NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	Super::NativeOnTurnStateChanged(Phase, ActivePlayerIndex, RoundNumber);
	RefreshActions(Phase);
}

bool UActionPanelWidget::CanUseItem_Implementation() const
{
	const APlayerController* PlayerController = GetOwningPlayer();
	const UInventoryComponent* Inventory = PlayerController ? PlayerController->FindComponentByClass<UInventoryComponent>() : nullptr;
	return Inventory && !Inventory->GetItems().IsEmpty();
}

void UActionPanelWidget::RefreshActions(ETurnPhase Phase)
{
	// A new turn state answers the last click, so the buttons follow the new phase from here.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RequestTimeoutTimer);
	}

	const bool bItemChoice = Phase == ETurnPhase::ItemChoice;
	const bool bReadyForSlot = Phase == ETurnPhase::ReadyForSlot;
	const bool bResolvingTile = Phase == ETurnPhase::ResolvingTile;

	// Items can only be picked during item choice, e.g. the turn may have ended while the screen was open.
	if (!bItemChoice || !IsLocalPlayersTurn())
	{
		CloseItemUseScreen();
	}

	if (!IsLocalPlayersTurn() || !(bItemChoice || bReadyForSlot || bResolvingTile))
	{
		HidePanel();
		return;
	}

	SetButtonEnabled(SkipItemButton, bItemChoice);
	SetButtonEnabled(UseItemButton, bItemChoice && CanUseItem());
	SetButtonEnabled(SpinButton, bReadyForSlot);
	SetButtonEnabled(EndTurnButton, bResolvingTile);

	if (StatusText)
	{
		StatusText->SetText(bItemChoice ? LOCTEXT("ItemChoiceStatus", "Your turn: use or skip an item")
			: bReadyForSlot ? LOCTEXT("ReadyForSlotStatus", "Spin!")
			: LOCTEXT("ResolvingTileStatus", "Done? End your turn"));
	}

	ShowPanel();
	OnActionStateChanged(Phase);
}

void UActionPanelWidget::HandleSkipItemClicked()
{
	LockButtons();
	if (AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController())
	{
		// On the host this runs straight away and the new turn state may already have re-enabled the buttons.
		PlayerController->RequestSkipItem();
	}
}

void UActionPanelWidget::HandleUseItemClicked()
{
	if (ItemUseScreen)
	{
		return;
	}

	ItemUseScreen = CreateWidget<UItemUseWidget>(GetOwningPlayer(), UItemUseWidget::StaticClass());
	if (!ItemUseScreen)
	{
		return;
	}

	// Above the HUD panels (10), below the tent curtain (100).
	ItemUseScreen->AddToViewport(50);
	ItemUseScreen->SetKeyboardFocus();
	ItemUseScreen->OnClosed.AddUObject(this, &UActionPanelWidget::HandleItemUseScreenClosed);
	OnUseItemRequested();
}

void UActionPanelWidget::HandleItemUseScreenClosed(bool bItemRequested)
{
	ItemUseScreen = nullptr;
	if (bItemRequested)
	{
		// Wait for the server to move the turn on, as with the other buttons.
		LockButtons();
	}
}

void UActionPanelWidget::CloseItemUseScreen()
{
	if (ItemUseScreen)
	{
		// Clears ItemUseScreen through HandleItemUseScreenClosed.
		ItemUseScreen->Cancel();
	}
}

void UActionPanelWidget::HandleSpinClicked()
{
	LockButtons();
	if (AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController())
	{
		PlayerController->RequestSpin();
	}
}

void UActionPanelWidget::HandleEndTurnClicked()
{
	LockButtons();
	if (AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController())
	{
		PlayerController->RequestEndTurn();
	}
}

void UActionPanelWidget::LockButtons()
{
	SetButtonEnabled(SkipItemButton, false);
	SetButtonEnabled(UseItemButton, false);
	SetButtonEnabled(SpinButton, false);
	SetButtonEnabled(EndTurnButton, false);

	// Set before the request is sent: on the host the answer arrives inside the request and clears it again.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RequestTimeoutTimer, this, &UActionPanelWidget::HandleRequestTimedOut,
			FMath::Max(0.5f, RequestTimeout), false);
	}
}

void UActionPanelWidget::HandleRequestTimedOut()
{
	UE_LOG(LogTemp, Verbose, TEXT("ActionPanelWidget: no answer from the server, enabling the buttons again."));
	RefreshActions(GetTurnPhase());
}

void UActionPanelWidget::SetButtonEnabled(UButton* Button, bool bEnabled)
{
	if (Button)
	{
		Button->SetIsEnabled(bEnabled);
	}
}

#undef LOCTEXT_NAMESPACE
