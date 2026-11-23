#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Shop/ChaosShopCatalog.h"
#include "Shop/ShopTile.h"
#include "ShopTransactionComponent.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChaosShopTest, "ChaosCarnival.Shop.CatalogAndTransactions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FChaosShopTest::RunTest(const FString& Parameters)
{
    const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
    TestEqual(TEXT("Eight chaos items"), Items.Num(), 8);
    TSet<UItemDefinition*> Unique;
    for (UItemDefinition* Item : Items)
    {
        Unique.Add(Item);
        TestTrue(TEXT("Positive price"), Item->Price > 0);
        TestFalse(TEXT("Description exists"), Item->Description.IsEmpty());
        TestNotNull(*FString::Printf(TEXT("%s has an icon"), *Item->Name.ToString()), Item->Icon.LoadSynchronous());
    }
    TestEqual(TEXT("Unique inventory identities"), Unique.Num(), 8);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World)) return false;
    AChaosCarnivalPlayerController* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
    PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
    UTicketComponent* Tickets = PC->PlayerState->FindComponentByClass<UTicketComponent>();
    TestFalse(TEXT("Cannot buy without tickets"), PC->Shop->TryPurchase(Items[0]));
    Tickets->AddTickets(100);
    PC->Shop->Server_AttemptPurchase(Items[0], -500);
    TestEqual(TEXT("Client price ignored"), Tickets->GetTickets(), 100 - Items[0]->Price);
    TestEqual(TEXT("Bought item delivered"), PC->Inventory->GetItemCount(Items[0]), 1);
    const int32 Before = Tickets->GetTickets();
    PC->Inventory->MaxSlots = 1;
    TestFalse(TEXT("Full inventory rejected"), PC->Shop->TryPurchase(Items[1]));
    TestEqual(TEXT("Full inventory costs nothing"), Tickets->GetTickets(), Before);
    TestTrue(TEXT("Existing stack can still be bought"), PC->Shop->TryPurchase(Items[0]));
    TestEqual(TEXT("Stack quantity"), PC->Inventory->GetItemCount(Items[0]), 2);
    const int32 After = Tickets->GetTickets();
    TestFalse(TEXT("Null rejected"), PC->Shop->TryPurchase(nullptr));
    TestFalse(TEXT("Noncatalog asset rejected"), PC->Shop->TryPurchase(NewObject<UItemDefinition>()));
    TestEqual(TEXT("Invalid items cost nothing"), Tickets->GetTickets(), After);
    AShopTile* Tile = World->SpawnActor<AShopTile>();
    TestEqual(TEXT("Shop tile has eight rows"), Tile->AvailableItems.Num(), 8);
    TestFalse(TEXT("Unknown legacy name rejected"), Tile->PurchaseItem(PC, TEXT("Fake"), 1));
    TestTrue(TEXT("Legacy purchase uses catalog"), Tile->PurchaseItem(PC, Items[0]->Name.ToString(), 0));
    World->DestroyWorld(false);
    return true;
}
#endif
