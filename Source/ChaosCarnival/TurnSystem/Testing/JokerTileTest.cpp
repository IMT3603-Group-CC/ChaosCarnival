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
	Manager->JokerTiles = {Board.Tiles[1], Board.Tiles[2], Board.Tiles[3], Board.Tiles[4]};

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

	Land(2, 0); // Pass the active first tile and stop on an inactive one.
	Land(1, 1);
	Land(1, 0);
	Land(2, 1);
	Land(3, 1);
	Land(4, 1);
	Land(4, 0);
	Land(1, 1); // After tile four, the first tile pays again.
	Board.Destroy();
	return true;
}

#endif
