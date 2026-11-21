#include "ShopTransactionComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemDefinition.h"
#include "Shop/ChaosShopCatalog.h"
#include "Shop/ChaosShopWidget.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Pawn.h"

UShopTransactionComponent::UShopTransactionComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
}

UInventoryComponent* UShopTransactionComponent::GetInventory() const
{
    const APlayerController* PC = Cast<APlayerController>(GetOwner());
    if (!PC) return nullptr;
    if (UInventoryComponent* Inventory = PC->FindComponentByClass<UInventoryComponent>()) return Inventory;
    if (PC->PlayerState)
    {
        if (UInventoryComponent* Inventory = PC->PlayerState->FindComponentByClass<UInventoryComponent>()) return Inventory;
    }
    return PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UInventoryComponent>() : nullptr;
}

UTicketComponent* UShopTransactionComponent::GetTickets() const
{
    const APlayerController* PC = Cast<APlayerController>(GetOwner());
    return PC && PC->PlayerState ? PC->PlayerState->FindComponentByClass<UTicketComponent>() : nullptr;
}

bool UShopTransactionComponent::TryPurchase(UItemDefinition* Item)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
    FText Message;
    bool bSuccess = false;
    UInventoryComponent* Inventory = GetInventory();
    UTicketComponent* Tickets = GetTickets();
    if (!Item || !UChaosShopCatalog::GetChaosItems().Contains(Item) || Item->Price <= 0)
        Message = NSLOCTEXT("Shop", "Unavailable", "This item is not sold here.");
    else if (!Inventory || !Tickets)
        Message = NSLOCTEXT("Shop", "NotReady", "Your inventory or tickets are not ready.");
    else if (!Inventory->CanAddItem(Item, 1))
        Message = NSLOCTEXT("Shop", "Full", "Your inventory is full.");
    else if (!Tickets->SpendTickets(Item->Price))
        Message = NSLOCTEXT("Shop", "Poor", "You need more tickets for that chaos!");
    else if (!Inventory->AddItem(Item, 1))
    {
        Tickets->AddTickets(Item->Price);
        Message = NSLOCTEXT("Shop", "Refund", "Purchase failed. Your tickets were refunded.");
    }
    else
    {
        bSuccess = true;
        Message = FText::Format(NSLOCTEXT("Shop", "Bought", "Bought {0}!"), Item->Name);
    }
    ClientPurchaseResult(bSuccess, Message);
    return bSuccess;
}

void UShopTransactionComponent::Server_AttemptPurchase_Implementation(UItemDefinition* Item, int32 Price)
{
    TryPurchase(Item);
}

void UShopTransactionComponent::ClientPurchaseResult_Implementation(bool bSuccess, const FText& Message)
{
    OnPurchaseResult.Broadcast(bSuccess, Message);
}

void UShopTransactionComponent::OpenShop()
{
    APlayerController* PC = Cast<APlayerController>(GetOwner());
    if (!PC || !PC->IsLocalController()) return;
    if (ShopWidget && ShopWidget->IsInViewport()) return;
    ShopWidget = CreateWidget<UChaosShopWidget>(PC, UChaosShopWidget::StaticClass());
    if (!ShopWidget) return;
    ShopWidget->SetShop(this);
    ShopWidget->AddToViewport(50);
    bPreviousMouseCursor = PC->bShowMouseCursor;
    if (AChaosCarnivalPlayerController* ChaosPC = Cast<AChaosCarnivalPlayerController>(PC))
    {
        ChaosPC->AddUIInputRequest(this);
    }
    PC->bShowMouseCursor = true;
    // UI only with focus on the shop, so Esc closes the shop instead of opening the pause menu.
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(ShopWidget->TakeWidget());
    PC->SetInputMode(InputMode);
}

void UShopTransactionComponent::ClientOpenShop_Implementation()
{
    OpenShop();
}

bool UShopTransactionComponent::IsShopOpen() const
{
    return ShopWidget && ShopWidget->IsInViewport();
}

void UShopTransactionComponent::CloseShop()
{
    if (!ShopWidget) return;
    ShopWidget->RemoveFromParent();
    ShopWidget = nullptr;
    if (AChaosCarnivalPlayerController* ChaosPC = Cast<AChaosCarnivalPlayerController>(GetOwner()))
    {
        // Back to whatever the open HUD panels need, e.g. the cursor for the End turn button.
        ChaosPC->RemoveUIInputRequest(this);
        ChaosPC->RefreshUIInputMode();
    }
    else if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
    {
        PC->bShowMouseCursor = bPreviousMouseCursor;
        PC->SetInputMode(FInputModeGameOnly());
    }
}
