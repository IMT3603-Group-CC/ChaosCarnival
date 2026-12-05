#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Inventory/InventoryComponent.h"
#include "Shop/ChaosShopCatalog.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemUseTest,
	"ChaosCarnival.Items.UseInventoryItem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * The active player can use one of their items during item choice, which moves the turn on to the slot machine.
 * Weapons need a rival who is still in the match; traps and utility items need no target.
 */
bool FItemUseTest::RunTest(const FString& Parameters)
{
	UClass* TileClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/ChaosCarnavial/Blueprints/BP_Tile.BP_Tile_C"));
	if (!TestNotNull(TEXT("Existing BP_Tile class"), TileClass)) return false;
	FArrayProperty* LinksProperty = FindFProperty<FArrayProperty>(TileClass, TEXT("AdjacentSpaces"));
	FObjectPropertyBase* LinkProperty = LinksProperty ? CastField<FObjectPropertyBase>(LinksProperty->Inner) : nullptr;
	if (!TestNotNull(TEXT("BP_Tile actor link array"), LinkProperty)) return false;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// A straight line of tiles: 0 -> 1 -> 2 -> 3.
	AActor* Tiles[4];
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Tiles[Index] = World->SpawnActor<AActor>(TileClass, FVector(Index * 300.f, 0, 0), FRotator::ZeroRotator, Spawn);
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FScriptArrayHelper Links(LinksProperty, LinksProperty->ContainerPtrToValuePtr<void>(Tiles[Index]));
		Links.EmptyAndAddValues(Index < 3 ? 1 : 0);
		if (Index < 3)
		{
			LinkProperty->SetObjectPropertyValue(Links.GetRawPtr(0), Tiles[Index + 1]);
		}
	}

	ATurnManager* Manager = World->SpawnActor<ATurnManager>();
	Manager->StartTile = Tiles[0];
	Manager->PlayerCount = 4;
	// This world doesn't tick, so items take effect at once instead of waiting for their use actions.
	Manager->bPlayItemActions = false;
	Manager->DispatchBeginPlay();

	TArray<AChaosCarnivalPlayerController*> Players;
	TArray<AChaosCarnivalPlayerState*> States;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
		PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
		PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
		Manager->RegisterPlayer(PC);
		Players.Add(PC);
		States.Add(PC->GetPlayerState<AChaosCarnivalPlayerState>());
	}
	TestEqual(TEXT("Player 1 starts with item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);

	const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
	UItemDefinition* Weapon = Items[0];
	UItemDefinition* Trap = Items[3];
	UItemDefinition* Utility = Items[5];
	if (!TestEqual(TEXT("Catalog weapon"), Weapon->Type, EItemType::Weapon)
		|| !TestEqual(TEXT("Catalog trap"), Trap->Type, EItemType::Trap)
		|| !TestEqual(TEXT("Catalog utility"), Utility->Type, EItemType::Utility))
	{
		return false;
	}
	for (AChaosCarnivalPlayerController* PC : Players)
	{
		PC->Inventory->AddItem(Weapon, 1);
		PC->Inventory->AddItem(Trap, 1);
		PC->Inventory->AddItem(Utility, 1);
	}

	auto FinishTurn = [&](int32 PlayerIndex)
	{
		Manager->ActivateSlot(PlayerIndex);
		Manager->OnSlotResult(1);
		// Walk until the move is done; Rocket Skates make it longer than the roll.
		for (int32 Step = 0; Step < 10 && Manager->CurrentPhase == ETurnPhase::Moving; ++Step)
		{
			Manager->StartNextTile();
			if (Manager->MovementDestination) Manager->CompleteTileStep();
		}
		Manager->OnTileResolved();
	};

	// Player 1: invalid requests change nothing.
	TestFalse(TEXT("A weapon can't target its user"), Manager->UseInventoryItem(0, Weapon, States[0]));
	TestFalse(TEXT("A weapon needs a target"), Manager->UseInventoryItem(0, Weapon, nullptr));
	TestFalse(TEXT("Only the active player can use items"), Manager->UseInventoryItem(1, Utility, nullptr));
	TestFalse(TEXT("Null items are rejected"), Manager->UseInventoryItem(0, nullptr, nullptr));
	TestFalse(TEXT("Items the player doesn't own are rejected"), Manager->UseInventoryItem(0, Items[1], States[1]));
	TestEqual(TEXT("Rejected requests keep item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
	TestEqual(TEXT("Rejected requests use nothing"), Players[0]->Inventory->GetItemCount(Weapon), 1);

	// Player 1 uses a utility item on themselves.
	TestTrue(TEXT("A utility item needs no target"), Manager->UseInventoryItem(0, Utility, nullptr));
	TestEqual(TEXT("The used item is gone"), Players[0]->Inventory->GetItemCount(Utility), 0);
	TestEqual(TEXT("Using an item moves on to the slot machine"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);
	TestFalse(TEXT("Only one item per turn"), Manager->UseInventoryItem(0, Trap, nullptr));
	FinishTurn(0);

	// Player 2 can't hit an eliminated rival, but can hit one still in the match.
	TestEqual(TEXT("Player 2's turn"), Manager->ActivePlayerIndex, 1);
	Manager->EliminatePlayer(3);
	TestFalse(TEXT("Eliminated rivals can't be hit"), Manager->UseInventoryItem(1, Weapon, States[3]));
	TestFalse(TEXT("Only player states are targets"), Manager->UseInventoryItem(1, Weapon, Tiles[2]));
	TestTrue(TEXT("A weapon hits a rival"), Manager->UseInventoryItem(1, Weapon, States[2]));
	TestEqual(TEXT("The weapon is gone"), Players[1]->Inventory->GetItemCount(Weapon), 0);
	FinishTurn(1);

	// Player 3 drops a trap; whatever target the client sends is ignored.
	TestEqual(TEXT("Player 3's turn"), Manager->ActivePlayerIndex, 2);
	TestTrue(TEXT("A trap goes on the user's tile"), Manager->UseInventoryItem(2, Trap, States[0]));
	TestEqual(TEXT("The trap is gone"), Players[2]->Inventory->GetItemCount(Trap), 0);
	TestEqual(TEXT("The trap moves on to the slot machine"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);

	Manager->Destroy();
	World->DestroyWorld(false);
	return true;
}

#endif
