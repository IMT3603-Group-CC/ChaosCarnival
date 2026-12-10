#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Minigames/MinigameManager.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Results/MatchWinnerLibrary.h"
#include "Settings/ChaosCarnivalSettings.h"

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
	TestTrue(TEXT("Only the other player is eligible in round two"), Eligible.Num() == 1 && Eligible[0] == Board.States[1]);
	TestEqual(TEXT("Both still count toward match standings"), UMatchWinnerLibrary::GetPlayersInMatch(GameState).Num(), 2);

	const auto* FirstCards = Board.States[0]->GetJokerCardComponent();
	const auto* SecondCards = Board.States[1]->GetJokerCardComponent();
	auto* Minigames = Board.World->SpawnActor<AMinigameManager>();
	const TGuardValue<TSoftObjectPtr<UWorld>> LevelOverride(GetMutableDefault<UChaosCarnivalSettings>()->MinigameLevelOverride,
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Minigames/HighStriker/L_HighStriker.L_HighStriker"))));
	Board.Manager->MinigameManager = Minigames;
	Board.Tiles[3]->Tags.Add(TEXT("MinigameTile"));
	Board.Manager->SkipItem(1);
	Board.Move(1, 1);
	TestEqual(TEXT("The unopposed player skips the tile minigame"), Board.Phase(), ETurnPhase::ResolvingTile);
	TestEqual(TEXT("The tile gives no extra Joker"), SecondCards->GetJokerCards(), 0);
	Board.Manager->OnTileResolved();
	TestFalse(TEXT("The end-of-round minigame never loads"), Minigames->IsPlayingMinigame());
	TestEqual(TEXT("The round advances immediately"), Board.Manager->GetRoundNumber(), 3);
	TestEqual(TEXT("The unopposed player gains one Joker"), SecondCards->GetJokerCards(), 1);
	TestEqual(TEXT("The suspended player gains no Joker"), FirstCards->GetJokerCards(), 0);
	TestEqual(TEXT("Player one starts round three"), Board.Manager->GetActivePlayerIndex(), 0);
	TestEqual(TEXT("Both can play minigames again"), UMatchWinnerLibrary::GetMinigamePlayers(GameState).Num(), 2);

	Board.Manager->MinigameManager = nullptr;
	Board.Tiles[2]->Tags.Add(TEXT("SuspensionTile"));
	Board.Tiles[4]->Tags.Add(TEXT("SuspensionTile"));
	Board.FinishTurn(0);
	Board.FinishTurn(1);
	TestEqual(TEXT("A fully suspended round advances automatically"), Board.Manager->GetRoundNumber(), 5);
	TestEqual(TEXT("A fully suspended round gives player one no Joker"), FirstCards->GetJokerCards(), 0);
	TestEqual(TEXT("A fully suspended round gives player two no further Joker"), SecondCards->GetJokerCards(), 1);

	GameState->RemovePlayerState(Board.States[0]);
	TestTrue(TEXT("A solo match can still start a minigame"), Minigames->StartRandomMinigame());
	Board.Destroy();
	return true;
}

#endif
