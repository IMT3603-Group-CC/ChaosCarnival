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
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"

/**
 * Test board for item tests: TileCount BP_Tiles in a straight line, a TurnManager and PlayerCount players,
 * each holding one of every item in Items. Player 1 starts with item choice.
 */
struct FItemTestBoard
{
	UWorld* World = nullptr;
	ATurnManager* Manager = nullptr;
	TArray<AActor*> Tiles;
	TArray<AChaosCarnivalPlayerController*> Players;
	TArray<AChaosCarnivalPlayerState*> States;

	bool Build(FAutomationTestBase& Test, int32 TileCount, int32 PlayerCount, const TArray<UItemDefinition*>& Items)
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
		Manager->DispatchBeginPlay();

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

	/** Moves the active player Steps tiles along the board, ending in ResolvingTile. */
	void Move(int32 PlayerIndex, int32 Steps)
	{
		Manager->ActivateSlot(PlayerIndex);
		Manager->OnSlotResult(Steps);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Manager->StartNextTile();
			if (Manager->MovementDestination) Manager->CompleteTileStep();
		}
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
