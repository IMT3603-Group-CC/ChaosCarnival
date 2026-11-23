#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "Minigames/MinigameManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMinigamePickListTest,
	"ChaosCarnival.Minigame.PickListPlaysEachGameOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Every minigame is picked once before any is picked again, and the list is filled again once it is empty.
 * The levels are only soft paths, so nothing is loaded.
 */
bool FMinigamePickListTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;

	AMinigameManager* Manager = World->SpawnActor<AMinigameManager>();
	if (!TestNotNull(TEXT("MinigameManager"), Manager)) return false;

	TestTrue(TEXT("No levels set: nothing to pick"), Manager->TakeNextMinigameLevel(4).IsNull());

	const TArray<TSoftObjectPtr<UWorld>> Levels = {
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Test/MinigameA.MinigameA"))),
		TSoftObjectPtr<UWorld>(),
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Test/MinigameB.MinigameB"))),
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Test/MinigameC.MinigameC"))),
	};
	Manager->MinigameLevels = Levels;

	for (int32 Cycle = 0; Cycle < 3; ++Cycle)
	{
		TSet<FSoftObjectPath> Picked;
		for (int32 Pick = 0; Pick < 3; ++Pick)
		{
			const TSoftObjectPtr<UWorld> Level = Manager->TakeNextMinigameLevel(4);
			TestFalse(TEXT("Empty entries are never picked"), Level.IsNull());
			TestFalse(TEXT("A game is not picked twice in one cycle"), Picked.Contains(Level.ToSoftObjectPath()));
			Picked.Add(Level.ToSoftObjectPath());
			TestEqual(TEXT("The picked game comes off the list"), Manager->GetRemainingMinigameCount(), 2 - Pick);
		}
		TestEqual(TEXT("Every game is played once per cycle"), Picked.Num(), 3);
	}

	Manager->Destroy();
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMinigameTileTest,
	"ChaosCarnival.Minigame.TileStartsMinigame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Landing on a tagged tile tries to start a minigame. When the players are back, a tile minigame ends the turn
 * and the end-of-round minigame starts the next round.
 */
bool FMinigameTileTest::RunTest(const FString& Parameters)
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

	// A straight line of tiles: 0 -> 1 -> 2 -> 3. Tile 1 is a minigame tile.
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
	AMinigameManager* Minigames = World->SpawnActor<AMinigameManager>();
	Tiles[1]->Tags.Add(Manager->MinigameTileTag);
	auto AdvanceTile = [&]()
	{
		Manager->StartNextTile();
		if (Manager->MovementDestination) Manager->CompleteTileStep();
	};
	Manager->StartTile = Tiles[0];
	Manager->MinigameManager = Minigames;
	Manager->PlayerCount = 3;
	Manager->DispatchBeginPlay();

	TArray<AChaosCarnivalPlayerController*> Players;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
		PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
		PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
		Manager->RegisterPlayer(PC);
		Players.Add(PC);
	}
	TestEqual(TEXT("Three players start the turn"), Manager->CurrentPhase, ETurnPhase::ItemChoice);

	// Player 1 lands on the minigame tile. This world has no levels or GameState, so no minigame can start,
	// and the turn goes on as normal.
	Manager->SkipItem(0);
	Manager->ActivateSlot(0);
	Manager->OnSlotResult(1);
	AdvanceTile();
	TestEqual(TEXT("Player 1 is on the minigame tile"),
		Players[0]->GetPlayerState<AChaosCarnivalPlayerState>()->CurrentTile.Get(), Tiles[1]);
	TestEqual(TEXT("A minigame that can't start leaves the turn in ResolvingTile"),
		Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	Manager->OnTileResolved();
	TestEqual(TEXT("End Turn still works after a failed minigame start"), Manager->ActivePlayerIndex, 1);

	// Player 2 lands on an ordinary tile.
	Manager->SkipItem(1);
	Manager->ActivateSlot(1);
	Manager->OnSlotResult(2);
	AdvanceTile();
	AdvanceTile();
	TestEqual(TEXT("An ordinary tile resolves as before"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	Manager->OnTileResolved();

	// Player 3 also lands on an ordinary tile.
	Manager->SkipItem(2);
	Manager->ActivateSlot(2);
	Manager->OnSlotResult(3);
	AdvanceTile();
	AdvanceTile();
	AdvanceTile();
	TestEqual(TEXT("Player 3 ends on the last tile"),
		Players[2]->GetPlayerState<AChaosCarnivalPlayerState>()->CurrentTile.Get(), Tiles[3]);

	// No end-of-round minigame can start either, so the round goes straight on to the next one.
	Manager->OnTileResolved();
	TestEqual(TEXT("A failed end-of-round minigame goes on to the next round"), Manager->RoundNumber, 2);
	TestEqual(TEXT("Player 1 starts round 2"), Manager->ActivePlayerIndex, 0);
	TestEqual(TEXT("Round 2 starts with item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);

	// Pretend player 1's landing started a minigame. Eliminating them mid-minigame must not start the next turn
	// while everyone is still playing; the turn passes on once the players are back on the board.
	Manager->CurrentPhase = ETurnPhase::PlayingMinigame;
	Manager->bPlayingTileMinigame = true;
	Manager->EliminatePlayer(0);
	TestEqual(TEXT("Elimination during a minigame waits for it to end"), Manager->CurrentPhase, ETurnPhase::PlayingMinigame);
	TestEqual(TEXT("The active player stays the same during the minigame"), Manager->ActivePlayerIndex, 0);
	{
		// The delegate calls HandleMinigameEnded through script, which this isolated world blocks without the guard.
		FEditorScriptExecutionGuard ScriptGuard;
		Minigames->OnMinigameEnded.Broadcast();
	}
	TestEqual(TEXT("The minigame ending ends the turn"), Manager->ActivePlayerIndex, 1);
	TestEqual(TEXT("The next player gets item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
	TestEqual(TEXT("A tile minigame doesn't change the round"), Manager->RoundNumber, 2);

	// Pretend the end of round 2 started the end-of-round minigame. When it ends, round 3 starts.
	Manager->MaxRounds = 3;
	Manager->ActivePlayerIndex = Manager->PlayerCount;
	Manager->CurrentPhase = ETurnPhase::PlayingMinigame;
	Manager->bPlayingTileMinigame = false;
	{
		FEditorScriptExecutionGuard ScriptGuard;
		Minigames->OnMinigameEnded.Broadcast();
	}
	TestEqual(TEXT("The end-of-round minigame ending starts the next round"), Manager->RoundNumber, 3);
	TestEqual(TEXT("Round 3 starts with the first player still in the match"), Manager->ActivePlayerIndex, 1);
	TestEqual(TEXT("Round 3 starts with item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);

	Manager->Destroy();
	Minigames->Destroy();
	World->DestroyWorld(false);
	return true;
}

#endif
