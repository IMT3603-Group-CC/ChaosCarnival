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

	if (UseItemButton)
	{
		UseItemButton->OnClicked.AddUniqueDynamic(this, &UActionPanelWidget::HandleUseItemClicked);
	}
	if (SpinButton)
	{
		SpinButton->OnClicked.AddUniqueDynamic(this, &UActionPanelWidget::HandleSpinClicked);
	}

	// The inventory can replicate after the turn state, so the buttons are set up again when it changes.
	const APlayerController* PlayerController = GetOwningPlayer();
	if (UInventoryComponent* Inventory = PlayerController ? PlayerController->FindComponentByClass<UInventoryComponent>() : nullptr)
	{
		Inventory->OnInventoryChanged.AddUniqueDynamic(this, &UActionPanelWidget::HandleInventoryChanged);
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

	// Items can only be picked during item choice, e.g. the turn may have ended while the screen was open.
	if (!bItemChoice || !IsLocalPlayersTurn())
	{
		CloseItemUseScreen();
	}

	// After the move there is nothing to press: the server ends the turn by itself.
	if (!IsLocalPlayersTurn() || !(bItemChoice || bReadyForSlot))
	{
		HidePanel();
		return;
	}

	// Spin is always there, so not using an item is just spinning. Use item is greyed out without items.
	const bool bHasItems = bItemChoice && CanUseItem();
	SetButtonEnabled(UseItemButton, bHasItems);
	SetButtonEnabled(SpinButton, true);

	if (StatusText)
	{
		StatusText->SetText(bHasItems ? LOCTEXT("ItemChoiceStatus", "Your turn: use an item or spin")
			: LOCTEXT("ReadyForSlotStatus", "Spin!"));
	}

	ShowPanel();
	OnActionStateChanged(Phase);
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
	// Read before the requests: on the host the skip below changes the phase straight away.
	const bool bSkipItemFirst = GetTurnPhase() == ETurnPhase::ItemChoice;

	LockButtons();
	if (AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController())
	{
		// In ItemChoice the server still waits for an item choice, so skip it first.
		// Both requests are reliable RPCs on the same controller, so they arrive in order.
		if (bSkipItemFirst)
		{
			PlayerController->RequestSkipItem();
		}
		PlayerController->RequestSpin();
	}
}

void UActionPanelWidget::HandleInventoryChanged()
{
	// Only ItemChoice depends on the inventory. While a click waits for an answer the buttons stay locked.
	const UWorld* World = GetWorld();
	const bool bWaitingForServer = World && World->GetTimerManager().IsTimerActive(RequestTimeoutTimer);
	if (GetTurnPhase() == ETurnPhase::ItemChoice && !bWaitingForServer)
	{
		RefreshActions(ETurnPhase::ItemChoice);
	}
}

void UActionPanelWidget::LockButtons()
{
	SetButtonEnabled(UseItemButton, false);
	SetButtonEnabled(SpinButton, false);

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
