#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Tiles/TileManager.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJokerTileTest, "ChaosCarnival.Board.JokerTile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJokerTileTest::RunTest(const FString& Parameters)
{
	FItemTestBoard Board;
	if (!Board.Build(*this, 5, 2, {}))
	{
		Board.Destroy();
		return false;
	}

	TActorIterator<ATileManager> Manager(Board.World);
	if (!TestTrue(TEXT("Board has a tile manager"), static_cast<bool>(Manager)))
	{
		Board.Destroy();
		return false;
	}
	Manager->JokerTiles = {nullptr, Board.Tiles[1], Board.Tiles[2], Board.Tiles[3], Board.Tiles[4], Board.Tiles[4]};
	Manager->DispatchBeginPlay();

	auto Land = [this, &Board](int32 Steps, int32 Reward)
	{
		const int32 Player = Board.ActivePlayer();
		auto* State = Board.States[Player];
		auto* Cards = State->GetJokerCardComponent();
		auto* OtherCards = Board.States[1 - Player]->GetJokerCardComponent();
		const int32 Before = Cards->GetJokerCards();
		const int32 OtherBefore = OtherCards->GetJokerCards();
		State->CurrentTile = Board.Tiles[0];
		State->PreviousTile = nullptr;
		Board.Manager->SkipItem(Player);
		Board.Move(Player, Steps);
		TestEqual(TEXT("Landed on the intended tile"), State->CurrentTile.Get(), Board.Tiles[Steps]);
		TestEqual(TEXT("Only an active landing pays one card"), Cards->GetJokerCards(), Before + Reward);
		TestEqual(TEXT("Other player's cards stay the same"), OtherCards->GetJokerCards(), OtherBefore);
		Board.Manager->OnTileResolved();
	};

	for (int32 Pickup = 0; Pickup < 3; ++Pickup)
	{
		const int32 Active = Board.Tiles.IndexOfByKey(Manager->ActiveJokerTile.Get());
		if (!TestTrue(TEXT("A configured Joker tile is active"), Active >= 1 && Active <= 4)) break;
		Land(Active == 4 ? 1 : 4, 0);
		Land(Active, 1);
		TestNotEqual(TEXT("Pickup moves the Joker to another tile"), Manager->ActiveJokerTile.Get(), Board.Tiles[Active]);
	}

	Manager->JokerTiles = {nullptr, Board.Tiles[4], Board.Tiles[4]};
	Manager->PickActiveJokerTile();
	Land(4, 1);
	Land(4, 1);
	Manager->JokerTiles = {nullptr};
	Manager->PickActiveJokerTile();
	TestNull(TEXT("No valid tiles leaves the Joker inactive"), Manager->ActiveJokerTile.Get());
	Board.Destroy();
	return true;
}

#endif
