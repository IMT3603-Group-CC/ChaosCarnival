#include "ShopTile.h"
#include "Shop/ChaosShopCatalog.h"
#include "ShopTransactionComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"

AShopTile::AShopTile()
{
    PrimaryActorTick.bCanEverTick = false;
    PopulateCatalog();
}

void AShopTile::PopulateCatalog()
{
    AvailableItems.Reset();
    for (UItemDefinition* Item : UChaosShopCatalog::GetChaosItems())
    {
        FTempShopItem& Entry = AvailableItems.AddDefaulted_GetRef();
        Entry.ItemName = Item->Name.ToString();
        Entry.Price = Item->Price;
        Entry.ItemAsset = Item;
    }
}

void AShopTile::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    // Replace legacy Blueprint placeholder rows before the shop can be used.
    PopulateCatalog();
}

void AShopTile::OpenShopInterface_Implementation()
{
    // Player 0 is the host on a listen server, so look for this machine's own player instead.
    OpenShopFor(GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr);
}

void AShopTile::OpenShopFor(APlayerController* Player)
{
    UShopTransactionComponent* Shop = Player ? Player->FindComponentByClass<UShopTransactionComponent>() : nullptr;
    if (!Shop) return;
    if (Player->IsLocalController())
    {
        Shop->OpenShop(this);
    }
    else if (Player->HasAuthority())
    {
        // A remote player's controller on the server: open it on their machine.
        Shop->ClientOpenShop(this);
    }
}

bool AShopTile::PurchaseItem(APlayerController* Buyer, FString ItemName, int32 ItemPrice)
{
    UShopTransactionComponent* Shop = Buyer ? Buyer->FindComponentByClass<UShopTransactionComponent>() : nullptr;
    if (!Shop) return false;
    for (UItemDefinition* Item : UChaosShopCatalog::GetChaosItems())
    {
        if (Item->Name.ToString() != ItemName) continue;
        if (Buyer->HasAuthority()) return Shop->TryPurchase(Item);
        // Only the buyer's own client may ask the server; it checks everything again.
        if (!Buyer->IsLocalController()) return false;
        Shop->Server_AttemptPurchase(Item, Item->Price);
        return true;
    }
    return false;
}
