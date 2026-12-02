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
#include "Movement/BoardPawnMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardTileMovementTest,
	"ChaosCarnival.Board.TileStepsAndBranchChoice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoardTileMovementTest::RunTest(const FString& Parameters)
{
	UClass* TileClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/ChaosCarnavial/Blueprints/BP_Tile.BP_Tile_C"));
	if (!TestNotNull(TEXT("Existing BP_Tile class"), TileClass)) return false;
	UClass* PlayerClass = LoadClass<ACharacter>(nullptr,
		TEXT("/Game/ChaosCarnavial/Blueprints/BP_CCplayer.BP_CCplayer_C"));
	if (!TestNotNull(TEXT("Existing board player Blueprint"), PlayerClass)) return false;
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
	Manager->PlayerCount = 4;
	auto AdvanceTile = [&]()
	{
		Manager->StartNextTile();
		if (Manager->MovementDestination) Manager->CompleteTileStep();
	};
	Manager->StartTile = Tiles[0];
	Manager->DispatchBeginPlay();
	TArray<AChaosCarnivalPlayerController*> Players;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
		PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
		PC->Possess(World->SpawnActor<ACharacter>(PlayerClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
		Manager->RegisterPlayer(PC);
		Players.Add(PC);
		const FVector Center = Tiles[0]->GetActorLocation() + FVector(0, 0, Manager->PawnHeightOffset);
		if (Players.Num() == 3)
		{
			const FVector A = Players[0]->GetPawn()->GetActorLocation();
			const FVector B = Players[1]->GetPawn()->GetActorLocation();
			const FVector C = Players[2]->GetPawn()->GetActorLocation();
			TestTrue(TEXT("The triangle is centered on the tile"), ((A + B + C) / 3.0).Equals(Center, 0.01));
			const double Side = FVector::Dist(A, B);
			TestTrue(TEXT("Three players form an equilateral triangle"), Side > 0.0 &&
				FMath::IsNearlyEqual(Side, FVector::Dist(B, C), 0.01) &&
				FMath::IsNearlyEqual(Side, FVector::Dist(C, A), 0.01));
		}
		if (Players.Num() == 4)
		{
			const FVector Corners[] = {{-50, -50, 0}, {50, -50, 0}, {-50, 50, 0}, {50, 50, 0}};
			for (int32 Seat = 0; Seat < 4; ++Seat)
			{
				TestEqual(TEXT("Four players occupy separate corners"), Players[Seat]->GetPawn()->GetActorLocation(), Center + Corners[Seat]);
			}
		}
	}
	AChaosCarnivalPlayerState* State = Players[0]->GetPlayerState<AChaosCarnivalPlayerState>();
	APawn* Pawn = Players[0]->GetPawn();
	UBoardPawnMovementComponent* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
	USkeletalMeshComponent* Mesh = Pawn->FindComponentByClass<USkeletalMeshComponent>();
	if (!TestNotNull(TEXT("Board animation component is installed"), Movement) ||
		!TestNotNull(TEXT("Idle creates an animation instance"), Mesh->GetSingleNodeInstance()))
	{
		World->DestroyWorld(false);
		return false;
	}
	TestEqual(TEXT("Waiting player plays idle"), Mesh->GetSingleNodeInstance()->GetCurrentAsset(),
		static_cast<UAnimationAsset*>(Movement->IdleAnimation));
	TestTrue(TEXT("Idle loops"), Mesh->GetSingleNodeInstance()->IsLooping());
	TestEqual(TEXT("Four players start the turn"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
	Manager->SkipItem(0);
	Manager->ActivateSlot(0);
	Manager->OnSlotResult(3);
	const FVector Start = Pawn->GetActorLocation();
	const FVector ForkCenter = Tiles[1]->GetActorLocation() + FVector(0, 0, Manager->PawnHeightOffset);
	Manager->StartNextTile();
	TestTrue(TEXT("Travel starts the movement state"), Movement->IsMoving());
	TestEqual(TEXT("Travelling player plays run"), Mesh->GetSingleNodeInstance()->GetCurrentAsset(),
		static_cast<UAnimationAsset*>(Movement->MovingAnimation));
	TestTrue(TEXT("Run loops"), Mesh->GetSingleNodeInstance()->IsLooping());
	TestEqual(TEXT("Starting travel does not teleport"), Pawn->GetActorLocation(), Start);
	TestEqual(TEXT("Departure does not consume a step"), Manager->PendingMovementSteps, 3);
	World->TimeSeconds += Manager->TileStepInterval * 0.5;
	Movement->TickComponent(Manager->TileStepInterval * 0.5f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Halfway through travel the pawn is between tiles"),
		Pawn->GetActorLocation().Equals(FMath::Lerp(Start, ForkCenter, 0.5f), 0.1f));
	TestEqual(TEXT("Current tile changes only on arrival"), State->CurrentTile.Get(), Tiles[0]);
	Manager->CompleteTileStep();
	TestEqual(TEXT("A lone player stands in the tile center"), Pawn->GetActorLocation(), ForkCenter);
	TestFalse(TEXT("Arrival stops the movement state"), Movement->IsMoving());
	TestEqual(TEXT("Arrival returns to idle"), Mesh->GetSingleNodeInstance()->GetCurrentAsset(),
		static_cast<UAnimationAsset*>(Movement->IdleAnimation));
	TestEqual(TEXT("First move follows one link"), State->CurrentTile.Get(), Tiles[1]);
	TestEqual(TEXT("Arrival remembers the tile stepped off"), State->PreviousTile.Get(), Tiles[0]);
	TestEqual(TEXT("First move consumes exactly one step"), Manager->PendingMovementSteps, 2);
	AdvanceTile();
	TestEqual(TEXT("Fork pauses at the current tile"), State->CurrentTile.Get(), Tiles[1]);
	TestEqual(TEXT("Fork offers both paths"), Manager->PendingPathChoices.Num(), 2);
	TestFalse(TEXT("Choosing a path keeps the pawn idle"), Movement->IsMoving());
	TestEqual(TEXT("Waiting does not consume a step"), Manager->PendingMovementSteps, 2);
	Manager->OnMovementFinished();
	TestEqual(TEXT("Premature completion is rejected"), Manager->CurrentPhase, ETurnPhase::Moving);
	const int32 RequestId = Manager->PathChoiceRequestId;
	TestFalse(TEXT("Other player cannot choose"), Manager->ChooseBoardPath(Players[1], 1, RequestId));
	TestFalse(TEXT("Invalid path rejected"), Manager->ChooseBoardPath(Players[0], 2, RequestId));
	TestFalse(TEXT("Stale request rejected"), Manager->ChooseBoardPath(Players[0], 1, RequestId - 1));
	TestTrue(TEXT("Active player chooses second path"), Manager->ChooseBoardPath(Players[0], 1, RequestId));
	TestFalse(TEXT("Duplicate choice rejected"), Manager->ChooseBoardPath(Players[0], 1, RequestId));
	AdvanceTile();
	TestEqual(TEXT("Chosen path consumes one step"), State->CurrentTile.Get(), Tiles[3]);
	TestEqual(TEXT("The step off the fork remembers the fork tile"), State->PreviousTile.Get(), Tiles[1]);
	TestEqual(TEXT("One step remains"), Manager->PendingMovementSteps, 1);
	AdvanceTile();
	TestEqual(TEXT("Third step reaches the next tile"), State->CurrentTile.Get(), Tiles[4]);
	TestEqual(TEXT("Completion resolves landing tile"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	Manager->OnTileResolved();
	TestEqual(TEXT("Turn advances once"), Manager->ActivePlayerIndex, 1);
	Manager->SkipItem(1);
	Manager->ActivateSlot(1);
	Manager->OnSlotResult(1);
	AdvanceTile();
	TestEqual(TEXT("Landing on a fork with no steps left does not request a choice"), Manager->PendingPathChoices.Num(), 0);
	TestEqual(TEXT("One-step turn resolves immediately after arrival"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);

	// Player 2 starts on the fork; the server test window must select for Player 2, not its own Player 1.
	Manager->StartTurn();
	Manager->SkipItem(1);
	Manager->ActivateSlot(1);
	Manager->OnSlotResult(2);
	AdvanceTile();
	ATurnSystemKeyTester* Tester = World->SpawnActor<ATurnSystemKeyTester>();
	Tester->TurnManager = Manager;
	TestEqual(TEXT("Second player reaches a fresh choice"), Manager->PendingPathChoices.Num(), 2);
	TestTrue(TEXT("Server test controls choose for the second player"), Tester->TryChooseBoardPath(1));
	TestFalse(TEXT("Server cannot submit the same choice twice"), Tester->TryChooseBoardPath(1));
	AdvanceTile();
	AdvanceTile();
	TestEqual(TEXT("Second player finishes the remaining steps"), Players[1]->GetPlayerState<AChaosCarnivalPlayerState>()->CurrentTile.Get(), Tiles[4]);
	TestEqual(TEXT("Second player's fork does not stall"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	const FVector EndCenter = Tiles[4]->GetActorLocation() + FVector(0, 0, Manager->PawnHeightOffset);
	TestEqual(TEXT("Two players stand left of center and right of center"), Pawn->GetActorLocation(), EndCenter + FVector(-32.5, 0, 0));
	TestEqual(TEXT("The second player stands right of center"), Players[1]->GetPawn()->GetActorLocation(), EndCenter + FVector(32.5, 0, 0));
	Manager->HandlePlayerLeft(Players[1]);
	TestEqual(TEXT("The remaining player returns to center"), Pawn->GetActorLocation(), EndCenter);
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
		Manager->PlayerCount = 4;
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
			const TArray<int32> Values = Manager->SlotMachine->GetMoveOptions();
			if (TestTrue(TEXT("Real slot produced a selectable result"), !Values.IsEmpty()))
			{
				TestTrue(TEXT("Choose first reel value"), Manager->SlotMachine->ChooseMove(0));
				TestEqual(TEXT("Chosen slot value becomes board step count"), Manager->PendingMovementSteps, Values[0]);
				TestEqual(TEXT("Slot choice starts movement"), Manager->CurrentPhase, ETurnPhase::Moving);
				AdvanceTile();
				TestEqual(TEXT("Real slot choice moves the active player"), State->CurrentTile.Get(), Tiles[1]);
				TestEqual(TEXT("Real slot choice consumes one step per tile"), Manager->PendingMovementSteps, Values[0] - 1);
			}
		}
	}
	Manager->CancelBoardMovement();
	Movement->StartTravel(Pawn->GetActorLocation() + FVector(300.f, 0, 0), 1.0f);
	World->TimeSeconds += 0.5;
	Movement->TickComponent(0.5f, LEVELTICK_All, nullptr);
	const FVector CancelledPosition = Pawn->GetActorLocation();
	Movement->StopTravel(false);
	World->TimeSeconds += 1.0;
	Movement->TickComponent(1.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Cancelled travel stays stopped"), Pawn->GetActorLocation(), CancelledPosition);
	TestEqual(TEXT("Cancelled travel returns to idle"), Mesh->GetSingleNodeInstance()->GetCurrentAsset(),
		static_cast<UAnimationAsset*>(Movement->IdleAnimation));
	World->DestroyWorld(false);
	return true;
}

#endif
