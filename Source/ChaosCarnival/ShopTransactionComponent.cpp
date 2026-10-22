#include "ShopTransactionComponent.h"

UShopTransactionComponent::UShopTransactionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}


void UShopTransactionComponent::Server_AttemptPurchase_Implementation(const FString& ItemName, int32 ItemPrice)
{
	// TODO (Issue #29): Check if player has enough Tickets via TicketSystem Component

	// TODO (Issue #29): Deduct the tickets from the player

	// TODO (Issue #53 / #42 Merge): Get the UInventoryComponent and call AddItem()

	// Sample/dummy, print a bright yellow warning to the server log to prove the network bridge works!
	UE_LOG(LogTemp, Warning, TEXT("SERVER AUTHENTICATED: Player purchased [%s] for [%d] tickets!"), *ItemName, ItemPrice);
}