#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/BoardPathTypes.h"
#include "TurnSystem/TurnManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTilesToNextShopTest,
	"ChaosCarnival.Board.TilesToNextShop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	/** Spawns real BP_Tiles in a test world and links them through their AdjacentSpaces arrays. */
	struct FShopDistanceBoard
	{
		UWorld* World = nullptr;
		UClass* TileClass = nullptr;
		FArrayProperty* LinksProperty = nullptr;
		FObjectPropertyBase* LinkProperty = nullptr;
		int32 SpawnedTiles = 0;

		AActor* SpawnTile()
		{
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FVector Location(SpawnedTiles++ * 300.f, 0, 0);
			AActor* Tile = World->SpawnActor<AActor>(TileClass, Location, FRotator::ZeroRotator, Spawn);
			// Start with no links, whatever the Blueprint's defaults are.
			Link(Tile, {});
			return Tile;
		}

		TArray<AActor*> SpawnTiles(int32 Count)
		{
			TArray<AActor*> Tiles;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Tiles.Add(SpawnTile());
			}
			return Tiles;
		}

		/** Links each tile to the next one: Tiles[0] -> Tiles[1] -> ... The last tile keeps its links. */
		void LinkLine(const TArray<AActor*>& Tiles)
		{
			for (int32 Index = 0; Index + 1 < Tiles.Num(); ++Index)
			{
				Link(Tiles[Index], {Tiles[Index + 1]});
			}
		}

		void Link(AActor* From, std::initializer_list<AActor*> To)
		{
			FScriptArrayHelper Links(LinksProperty, LinksProperty->ContainerPtrToValuePtr<void>(From));
			Links.EmptyAndAddValues(static_cast<int32>(To.size()));
			int32 Index = 0;
			for (AActor* Next : To)
			{
				LinkProperty->SetObjectPropertyValue(Links.GetRawPtr(Index++), Next);
			}
		}
	};
}

/**
 * FBoardTileLinks::GetStepsToNextTileWithTag finds the nearest shop ahead on lines, forks and loops, and
 * AChaosCarnivalPlayerController::GetTilesToNextShop(Text) reads it from the player's current tile.
 */
bool FTilesToNextShopTest::RunTest(const FString& Parameters)
{
	FShopDistanceBoard Board;
	Board.TileClass = LoadClass<AActor>(nullptr, TEXT("/Game/ChaosCarnavial/Blueprints/BP_Tile.BP_Tile_C"));
	if (!TestNotNull(TEXT("Existing BP_Tile class"), Board.TileClass)) return false;
	Board.LinksProperty = FindFProperty<FArrayProperty>(Board.TileClass, TEXT("AdjacentSpaces"));
	Board.LinkProperty = Board.LinksProperty ? CastField<FObjectPropertyBase>(Board.LinksProperty->Inner) : nullptr;
	if (!TestNotNull(TEXT("BP_Tile actor link array"), Board.LinkProperty)) return false;

	Board.World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), Board.World)) return false;

	ATurnManager* Manager = Board.World->SpawnActor<ATurnManager>();
	const FName ShopTag = Manager->GetShopTileTag();
	TestEqual(TEXT("Shop tiles use the ShopTile tag"), ShopTag, FName(TEXT("ShopTile")));

	// A straight line: 0 -> 1 -> 2 -> 3. Tile 2 is a shop.
	const TArray<AActor*> Line = Board.SpawnTiles(4);
	Board.LinkLine(Line);
	Line[2]->Tags.Add(ShopTag);
	TestEqual(TEXT("Line: two tiles from the start"), FBoardTileLinks::GetStepsToNextTileWithTag(Line[0], ShopTag), 2);
	TestEqual(TEXT("Line: the next tile is the shop"), FBoardTileLinks::GetStepsToNextTileWithTag(Line[1], ShopTag), 1);
	TestEqual(TEXT("Line: standing on the last shop, none lies ahead"),
		FBoardTileLinks::GetStepsToNextTileWithTag(Line[2], ShopTag), INDEX_NONE);
	TestEqual(TEXT("Line: at the end of the path"), FBoardTileLinks::GetStepsToNextTileWithTag(Line[3], ShopTag), INDEX_NONE);

	// A fork: 0 -> A1 -> A2 (shop), and 0 -> B1 -> B2 -> B3 (shop). The longer path is listed first.
	AActor* ForkStart = Board.SpawnTile();
	const TArray<AActor*> PathA = Board.SpawnTiles(2);
	const TArray<AActor*> PathB = Board.SpawnTiles(3);
	Board.Link(ForkStart, {PathB[0], PathA[0]});
	Board.LinkLine(PathA);
	Board.LinkLine(PathB);
	PathA.Last()->Tags.Add(ShopTag);
	PathB.Last()->Tags.Add(ShopTag);
	TestEqual(TEXT("Fork: the nearest shop down either path"), FBoardTileLinks::GetStepsToNextTileWithTag(ForkStart, ShopTag), 2);

	// A loop: 0 (shop) -> 1 -> 2 -> 0.
	const TArray<AActor*> Loop = Board.SpawnTiles(3);
	Board.LinkLine(Loop);
	Board.Link(Loop[2], {Loop[0]});
	Loop[0]->Tags.Add(ShopTag);
	TestEqual(TEXT("Loop: standing on the only shop counts the way round to it"),
		FBoardTileLinks::GetStepsToNextTileWithTag(Loop[0], ShopTag), 3);
	TestEqual(TEXT("Loop: one tile before the shop"), FBoardTileLinks::GetStepsToNextTileWithTag(Loop[2], ShopTag), 1);

	// A loop with no shop must end, not walk round forever.
	const TArray<AActor*> EmptyLoop = Board.SpawnTiles(3);
	Board.LinkLine(EmptyLoop);
	Board.Link(EmptyLoop[2], {EmptyLoop[0]});
	TestEqual(TEXT("Loop without a shop"), FBoardTileLinks::GetStepsToNextTileWithTag(EmptyLoop[0], ShopTag), INDEX_NONE);

	TestEqual(TEXT("No start tile"), FBoardTileLinks::GetStepsToNextTileWithTag(nullptr, ShopTag), INDEX_NONE);
	TestEqual(TEXT("No tag"), FBoardTileLinks::GetStepsToNextTileWithTag(Line[0], NAME_None), INDEX_NONE);

	// The player controller reads the player's current tile and the TurnManager's tag.
	auto* PC = Board.World->SpawnActor<AChaosCarnivalPlayerController>();
	auto* PS = Board.World->SpawnActor<AChaosCarnivalPlayerState>();
	PC->PlayerState = PS;
	TestEqual(TEXT("Unknown tile: no count"), PC->GetTilesToNextShop(), INDEX_NONE);
	TestTrue(TEXT("Unknown tile: no text"), PC->GetTilesToNextShopText().IsEmpty());

	PS->CurrentTile = Line[1];
	TestEqual(TEXT("Controller: one tile"), PC->GetTilesToNextShop(), 1);
	TestEqual(TEXT("Controller: singular text"), PC->GetTilesToNextShopText().ToString(), FString(TEXT("Next shop: 1 tile")));

	// The answer is cached per tile, so moving the player must give a new one.
	PS->CurrentTile = Line[0];
	TestEqual(TEXT("Controller: moved back, two tiles"), PC->GetTilesToNextShop(), 2);
	TestEqual(TEXT("Controller: plural text"), PC->GetTilesToNextShopText().ToString(), FString(TEXT("Next shop: 2 tiles")));

	PS->CurrentTile = Line[3];
	TestEqual(TEXT("Controller: no shop ahead"), PC->GetTilesToNextShop(), INDEX_NONE);
	TestEqual(TEXT("Controller: no shop text"), PC->GetTilesToNextShopText().ToString(), FString(TEXT("No shop ahead")));

	Board.World->DestroyWorld(false);
	return true;
}

#endif
