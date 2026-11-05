#include "ShopTransactionComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemDefinition.h"
#include "ticketManagenent/TicketPlayerState.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Controller.h"

UShopTransactionComponent::UShopTransactionComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UShopTransactionComponent::Server_AttemptPurchase_Implementation(UItemDefinition* Item, int32 Price)
{
    UE_LOG(LogTemp, Warning, TEXT("SHOP DEBUG: Server_AttemptPurchase RPC reached the server!"));

    if (!Item)
    {
        UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: Invalid Item passed to server!"));
        return;
    }

    AActor* OwningPlayer = GetOwner();
    if (!OwningPlayer)
    {
        UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: OwningPlayer is NULL!"));
        return;
    }

    AController* OwningController = Cast<AController>(OwningPlayer);
    if (!OwningController)
    {
        UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: Owner is not a Controller!"));
        return;
    }

    if (!OwningController->PlayerState)
    {
        UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: Controller has no PlayerState!"));
        return;
    }

    ATicketPlayerState* TicketPS = Cast<ATicketPlayerState>(OwningController->PlayerState);
    if (!TicketPS)
    {
        UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: PlayerState is NOT set to TicketPlayerState in BP_TestGameMode!"));
        return;
    }

    if (TicketPS->SpendTickets(Price))
    {
        UInventoryComponent* Inventory = OwningPlayer->FindComponentByClass<UInventoryComponent>();
        if (Inventory)
        {
            Inventory->AddItem(Item, 1);
            UE_LOG(LogTemp, Warning, TEXT("SHOP SUCCESS: [%s] purchased for %d tickets and sent to inventory!"), *Item->Name.ToString(), Price);
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: Player has no InventoryComponent attached!"));
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("SHOP FAILURE: Insufficient tickets (Current: %d, Price: %d)."), TicketPS->GetTickets(), Price);
    }
}