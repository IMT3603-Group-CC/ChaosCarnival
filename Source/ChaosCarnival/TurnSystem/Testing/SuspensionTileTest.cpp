#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Results/MatchWinnerLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSuspensionTileTest, "ChaosCarnival.Board.SuspensionTile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSuspensionTileTest::RunTest(const FString& Parameters)
{
	FItemTestBoard Board;
	if (!Board.Build(*this, 6, 2, {}))
	{
		Board.Destroy();
		return false;
	}

	auto* GameState = Board.World->SpawnActor<AChaosCarnivalGameState>();
	Board.World->SetGameState(GameState);
	for (auto* Player : Board.States) GameState->AddPlayerState(Player);
	Board.Tiles[1]->Tags.Add(TEXT("SuspensionTile"));
	Board.FinishTurn(0);
	TestEqual(TEXT("Landing schedules the next round"), Board.States[0]->SuspendedRound, 2);
	TestEqual(TEXT("Both can play this round's minigame"), UMatchWinnerLibrary::GetMinigamePlayers(GameState).Num(), 2);

	Board.Manager->SkipItem(1);
	Board.Move(1, 2);
	Board.Manager->OnTileResolved();
	TestEqual(TEXT("Passing over the tile gives no suspension"), Board.States[1]->SuspendedRound, INDEX_NONE);
	TestEqual(TEXT("Only the other player takes a turn in round two"), Board.Manager->GetActivePlayerIndex(), 1);
	auto Eligible = UMatchWinnerLibrary::GetMinigamePlayers(GameState);
	TestTrue(TEXT("Only the other player can enter a round-two minigame"), Eligible.Num() == 1 && Eligible[0] == Board.States[1]);
	TestEqual(TEXT("Both still count toward match standings"), UMatchWinnerLibrary::GetPlayersInMatch(GameState).Num(), 2);

	Board.FinishTurn(1);
	TestEqual(TEXT("Player one starts round three"), Board.Manager->GetActivePlayerIndex(), 0);
	TestEqual(TEXT("Both can play minigames again"), UMatchWinnerLibrary::GetMinigamePlayers(GameState).Num(), 2);

	Board.Tiles[2]->Tags.Add(TEXT("SuspensionTile"));
	Board.Tiles[4]->Tags.Add(TEXT("SuspensionTile"));
	Board.FinishTurn(0);
	Board.FinishTurn(1);
	TestEqual(TEXT("A fully suspended round advances automatically"), Board.Manager->GetRoundNumber(), 5);
	Board.Destroy();
	return true;
}

#endif
