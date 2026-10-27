#include "ShopTransactionComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemDefinition.h"

UShopTransactionComponent::UShopTransactionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}


void UShopTransactionComponent::Server_AttemptPurchase_Implementation(UItemDefinition* Item, int32 Price)
{
	// TODO (Issue #29): Check if player has enough Tickets via TicketSystem Component

	// TODO (Issue #29): Deduct the tickets from the player

	// TODO (Issue #53 / #42 Merge): Get the UInventoryComponent and call AddItem()

	// Sample/dummy, print a bright yellow warning to the server log to prove the network bridge works!
	if (!Item)
	{
		UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: Invalid Item passed to server!"));
		return;
	}

	AActor* OwningPlayer = GetOwner();
	if (OwningPlayer)
	{
		UInventoryComponent* Inventory = OwningPlayer->FindComponentByClass<UInventoryComponent>();

		if (Inventory)
		{
			// Call your teammate's AddItem function, defaulting to a quantity of 1
			Inventory->AddItem(Item, 1);

			// Read the item's FText Name for the success log
			UE_LOG(LogTemp, Warning, TEXT("SHOP SUCCESS: [%s] purchased and sent to inventory!"), *Item->Name.ToString());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("SHOP ERROR: Player has no InventoryComponent attached!"));
		}
	}
}