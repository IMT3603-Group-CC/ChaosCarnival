// Fill out your copyright notice in the Description page of Project Settings.


#include "ShopTile.h"
//#include "TicketPlayerState.h"
#include "GameFramework/PlayerController.h"

// Sets default values
AShopTile::AShopTile()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

}

bool AShopTile::PurchaseItem(APlayerController* Buyer, FString ItemName, int32 ItemPrice)
{
    if (!Buyer) return false;

    // TODO: Uncomments after merging teammate's TicketPlayerState branch!
    /*
    ATicketPlayerState* TicketPS = Buyer->GetPlayerState<ATicketPlayerState>();
    if (TicketPS)
    {
        return TicketPS->SpendTickets(ItemPrice);
    }
    */

    // Temporary mock success for UI testing on this branch
    UE_LOG(LogTemp, Warning, TEXT("Simulated purchase of %s for %d tickets by %s!"), *ItemName, ItemPrice, *Buyer->GetName());
    return true;
}
