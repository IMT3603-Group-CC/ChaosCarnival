#include "ShopTile.h"
#include "Shop/ChaosShopCatalog.h"
#include "ShopTransactionComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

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
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
    {
        if (UShopTransactionComponent* Shop = PC->FindComponentByClass<UShopTransactionComponent>()) Shop->OpenShop();
    }
}

bool AShopTile::PurchaseItem(APlayerController* Buyer, FString ItemName, int32 ItemPrice)
{
    if (!HasAuthority() || !Buyer) return false;
    UShopTransactionComponent* Shop = Buyer->FindComponentByClass<UShopTransactionComponent>();
    if (!Shop) return false;
    for (UItemDefinition* Item : UChaosShopCatalog::GetChaosItems())
    {
        if (Item->Name.ToString() == ItemName) return Shop->TryPurchase(Item);
    }
    return false;
}
