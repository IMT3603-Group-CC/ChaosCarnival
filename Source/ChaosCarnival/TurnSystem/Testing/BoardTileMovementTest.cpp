#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "UObject/Script.h"
#include "TurnSystem/Testing/TurnSystemKeyTester.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardTileMovementTest,
	"ChaosCarnival.Board.TileStepsAndBranchChoice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoardTileMovementTest::RunTest(const FString& Parameters)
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
	AActor* Tiles[5];
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Tiles[Index] = World->SpawnActor<AActor>(TileClass, FVector(Index * 300.f, 0, 0), FRotator::ZeroRotator, Spawn);
	}
	auto SetLinks = [&](AActor* Tile, const TArray<AActor*>& Next)
	{
		FScriptArrayHelper Links(LinksProperty, LinksProperty->ContainerPtrToValuePtr<void>(Tile));
		Links.EmptyAndAddValues(Next.Num());
		for (int32 Index = 0; Index < Next.Num(); ++Index)
		{
			LinkProperty->SetObjectPropertyValue(Links.GetRawPtr(Index), Next[Index]);
		}
	};
	SetLinks(Tiles[0], {Tiles[1]});
	SetLinks(Tiles[1], {Tiles[2], Tiles[3]});
	SetLinks(Tiles[2], {});
	SetLinks(Tiles[3], {Tiles[4]});
	SetLinks(Tiles[4], {});

	ATurnManager* Manager = World->SpawnActor<ATurnManager>();
	Manager->StartTile = Tiles[0];
	Manager->DispatchBeginPlay();
	TArray<AChaosCarnivalPlayerController*> Players;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
		PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
		PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
		Manager->RegisterPlayer(PC);
		Players.Add(PC);
	}
	AChaosCarnivalPlayerState* State = Players[0]->GetPlayerState<AChaosCarnivalPlayerState>();
	TestEqual(TEXT("Four players start the turn"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
	Manager->SkipItem(0);
	Manager->ActivateSlot(0);
	Manager->OnSlotResult(3);
	Manager->TeleportToNextTile();
	TestEqual(TEXT("First teleport follows one link"), State->CurrentTile.Get(), Tiles[1]);
	TestEqual(TEXT("First teleport consumes exactly one step"), Manager->PendingMovementSteps, 2);
	Manager->TeleportToNextTile();
	TestEqual(TEXT("Fork pauses at the current tile"), State->CurrentTile.Get(), Tiles[1]);
	TestEqual(TEXT("Fork offers both paths"), Manager->PendingPathChoices.Num(), 2);
	TestEqual(TEXT("Waiting does not consume a step"), Manager->PendingMovementSteps, 2);
	Manager->OnMovementFinished();
	TestEqual(TEXT("Premature completion is rejected"), Manager->CurrentPhase, ETurnPhase::Moving);
	const int32 RequestId = Manager->PathChoiceRequestId;
	TestFalse(TEXT("Other player cannot choose"), Manager->ChooseBoardPath(Players[1], 1, RequestId));
	TestFalse(TEXT("Invalid path rejected"), Manager->ChooseBoardPath(Players[0], 2, RequestId));
	TestFalse(TEXT("Stale request rejected"), Manager->ChooseBoardPath(Players[0], 1, RequestId - 1));
	TestTrue(TEXT("Active player chooses second path"), Manager->ChooseBoardPath(Players[0], 1, RequestId));
	TestFalse(TEXT("Duplicate choice rejected"), Manager->ChooseBoardPath(Players[0], 1, RequestId));
	Manager->TeleportToNextTile();
	TestEqual(TEXT("Chosen path consumes one step"), State->CurrentTile.Get(), Tiles[3]);
	TestEqual(TEXT("One step remains"), Manager->PendingMovementSteps, 1);
	Manager->TeleportToNextTile();
	TestEqual(TEXT("Third step reaches the next tile"), State->CurrentTile.Get(), Tiles[4]);
	TestEqual(TEXT("Completion resolves landing tile"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	Manager->OnTileResolved();
	TestEqual(TEXT("Turn advances once"), Manager->ActivePlayerIndex, 1);
	Manager->SkipItem(1);
	Manager->ActivateSlot(1);
	Manager->OnSlotResult(1);
	Manager->TeleportToNextTile();
	TestEqual(TEXT("Landing on a fork with no steps left does not request a choice"), Manager->PendingPathChoices.Num(), 0);
	TestEqual(TEXT("One-step turn resolves immediately after its teleport"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);

	// Player 2 starts on the fork; the server test window must select for Player 2, not its own Player 1.
	Manager->StartTurn();
	Manager->SkipItem(1);
	Manager->ActivateSlot(1);
	Manager->OnSlotResult(2);
	Manager->TeleportToNextTile();
	ATurnSystemKeyTester* Tester = World->SpawnActor<ATurnSystemKeyTester>();
	Tester->TurnManager = Manager;
	TestEqual(TEXT("Second player reaches a fresh choice"), Manager->PendingPathChoices.Num(), 2);
	TestTrue(TEXT("Server test controls choose for the second player"), Tester->TryChooseBoardPath(1));
	TestFalse(TEXT("Server cannot submit the same choice twice"), Tester->TryChooseBoardPath(1));
	Manager->TeleportToNextTile();
	Manager->TeleportToNextTile();
	TestEqual(TEXT("Second player finishes the remaining steps"), Players[1]->GetPlayerState<AChaosCarnivalPlayerState>()->CurrentTile.Get(), Tiles[4]);
	TestEqual(TEXT("Second player's fork does not stall"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	Tester->Destroy();

	Manager->Destroy();
	UClass* SlotClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/Casino_Free/Actors/SlotMachine_logic.SlotMachine_logic_C"));
	if (TestNotNull(TEXT("Existing slot machine Blueprint"), SlotClass))
	{
		// This isolated world has no GameMode to initialize actor script dispatch.
		FEditorScriptExecutionGuard ScriptGuard;
		AActor* SlotActor = World->SpawnActor<AActor>(SlotClass, FVector(0, 3000, 0), FRotator::ZeroRotator, Spawn);
		SlotActor->DispatchBeginPlay();
		Manager = World->SpawnActor<ATurnManager>();
		Manager->StartTile = Tiles[0];
		Manager->SlotMachineActor = SlotActor;
		Manager->DispatchBeginPlay();
		for (AChaosCarnivalPlayerController* PC : Players) Manager->RegisterPlayer(PC);
		TestTrue(TEXT("Placed slot Blueprint connects to TurnManager"), Manager->HasSlotMachine());
		Manager->SkipItem(0);
		if (TestTrue(TEXT("Real slot reels can spin"), Manager->ActivateSlot(0)))
		{
			for (int32 Tick = 0; Tick < 60 && Manager->SlotMachine->IsSpinning(); ++Tick)
			{
				Manager->SlotMachine->TickComponent(0.5f, LEVELTICK_All, nullptr);
			}
			const TArray<int32> Values = Manager->SlotMachine->GetRolledValues();
			if (TestTrue(TEXT("Real slot produced a selectable result"), !Values.IsEmpty()))
			{
				TestTrue(TEXT("Choose first reel value"), Manager->SlotMachine->ChooseMove(0));
				TestEqual(TEXT("Chosen slot value becomes board step count"), Manager->PendingMovementSteps, Values[0]);
				TestEqual(TEXT("Slot choice starts movement"), Manager->CurrentPhase, ETurnPhase::Moving);
				Manager->TeleportToNextTile();
				TestEqual(TEXT("Real slot choice moves the active player"), State->CurrentTile.Get(), Tiles[1]);
				TestEqual(TEXT("Real slot choice consumes one step per tile"), Manager->PendingMovementSteps, Values[0] - 1);
			}
		}
	}
	World->DestroyWorld(false);
	return true;
}

#endif
