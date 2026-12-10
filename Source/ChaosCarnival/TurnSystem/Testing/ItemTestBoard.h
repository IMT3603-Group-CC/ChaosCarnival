#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemDefinition.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"

/**
 * Test board for item tests: TileCount BP_Tiles in a straight line, a TurnManager and PlayerCount players,
 * each holding one of every item in Items. Player 1 starts with item choice. Items take effect at once.
 */
struct FItemTestBoard
{
	UWorld* World = nullptr;
	ATurnManager* Manager = nullptr;
	TArray<AActor*> Tiles;
	TArray<AChaosCarnivalPlayerController*> Players;
	TArray<AChaosCarnivalPlayerState*> States;

	/**
	 * @param bWithSlotMachine Also connects the real slot machine Blueprint. Its script needs an
	 *        FEditorScriptExecutionGuard around the whole test, as this world has no GameMode.
	 */
	bool Build(FAutomationTestBase& Test, int32 TileCount, int32 PlayerCount, const TArray<UItemDefinition*>& Items,
		bool bWithSlotMachine = false)
	{
		UClass* TileClass = LoadClass<AActor>(nullptr, TEXT("/Game/ChaosCarnavial/Blueprints/BP_Tile.BP_Tile_C"));
		FArrayProperty* LinksProperty = TileClass ? FindFProperty<FArrayProperty>(TileClass, TEXT("AdjacentSpaces")) : nullptr;
		FObjectPropertyBase* LinkProperty = LinksProperty ? CastField<FObjectPropertyBase>(LinksProperty->Inner) : nullptr;
		if (!Test.TestNotNull(TEXT("BP_Tile actor link array"), LinkProperty)) return false;

		World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!Test.TestNotNull(TEXT("Isolated test world"), World)) return false;
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			Tiles.Add(World->SpawnActor<AActor>(TileClass, FVector(Index * 300.f, 0, 0), FRotator::ZeroRotator, Spawn));
		}
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			FScriptArrayHelper Links(LinksProperty, LinksProperty->ContainerPtrToValuePtr<void>(Tiles[Index]));
			const bool bHasNext = Index + 1 < TileCount;
			Links.EmptyAndAddValues(bHasNext ? 1 : 0);
			if (bHasNext)
			{
				LinkProperty->SetObjectPropertyValue(Links.GetRawPtr(0), Tiles[Index + 1]);
			}
		}

		Manager = World->SpawnActor<ATurnManager>();
		Manager->StartTile = Tiles[0];
		Manager->PlayerCount = PlayerCount;
		// This world doesn't tick, so items take effect at once instead of waiting for their use actions.
		Manager->bPlayItemActions = false;
		// These tests end turns themselves with OnTileResolved, and some tick the timers while in ResolvingTile.
		Manager->AutoEndTurnDelay = 0.f;
		if (bWithSlotMachine)
		{
			UClass* SlotClass = LoadClass<AActor>(nullptr, TEXT("/Game/Casino_Free/Actors/SlotMachine_logic.SlotMachine_logic_C"));
			if (!Test.TestNotNull(TEXT("Existing slot machine Blueprint"), SlotClass)) return false;
			AActor* SlotActor = World->SpawnActor<AActor>(SlotClass, FVector(0, 3000, 0), FRotator::ZeroRotator, Spawn);
			SlotActor->DispatchBeginPlay();
			Manager->SlotMachineActor = SlotActor;
		}
		Manager->DispatchBeginPlay();
		if (bWithSlotMachine && !Test.TestTrue(TEXT("Slot machine connects to the TurnManager"), Manager->HasSlotMachine()))
		{
			return false;
		}

		for (int32 Index = 0; Index < PlayerCount; ++Index)
		{
			auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
			PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
			PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
			Manager->RegisterPlayer(PC);
			for (UItemDefinition* Item : Items)
			{
				PC->Inventory->AddItem(Item, 1);
			}
			Players.Add(PC);
			States.Add(PC->GetPlayerState<AChaosCarnivalPlayerState>());

			// This world never initializes its actors, so give health its starting value like a real match does.
			UActorComponent* Health = States.Last()->GetHealthComponent();
			if (Health && !Health->HasBeenInitialized())
			{
				Health->InitializeComponent();
			}
		}
		return Test.TestEqual(TEXT("Player 1 starts with item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
	}

	ETurnPhase Phase() const { return Manager->CurrentPhase; }
	int32 ActivePlayer() const { return Manager->ActivePlayerIndex; }

	/** The test world does not tick, so tick the slot machine until its reels stop. */
	void TickUntilReelsStop()
	{
		for (int32 Tick = 0; Tick < 60 && Manager->SlotMachine && Manager->SlotMachine->IsSpinning(); ++Tick)
		{
			Manager->SlotMachine->TickComponent(0.5f, LEVELTICK_All, nullptr);
		}
	}

	/** Walks the active player until the move is done. */
	void FinishMoving()
	{
		for (int32 Step = 0; Step < 50 && Manager->CurrentPhase == ETurnPhase::Moving; ++Step)
		{
			Manager->StartNextTile();
			if (Manager->MovementDestination) Manager->CompleteTileStep();
		}
	}

	/** Moves the active player Steps tiles along the board, ending in ResolvingTile. */
	void Move(int32 PlayerIndex, int32 Steps)
	{
		Manager->ActivateSlot(PlayerIndex);
		if (Manager->SlotMachine)
		{
			// Let the reels stop and drop the values, so the move is exactly Steps (plus any bonus).
			TickUntilReelsStop();
			Manager->CancelSlotChoice();
		}
		Manager->OnSlotResult(Steps);
		FinishMoving();
	}

	/** Spins 1 and ends the turn, so the next player gets item choice. Skips the item first if still in item choice. */
	void FinishTurn(int32 PlayerIndex)
	{
		if (Manager->CurrentPhase == ETurnPhase::ItemChoice)
		{
			Manager->SkipItem(PlayerIndex);
		}
		Move(PlayerIndex, 1);
		Manager->OnTileResolved();
	}

	void Destroy()
	{
		if (Manager) Manager->Destroy();
		if (World) World->DestroyWorld(false);
	}
};

#endif
