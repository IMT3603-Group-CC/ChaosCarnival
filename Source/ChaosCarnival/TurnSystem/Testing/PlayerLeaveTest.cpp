#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/Testing/ItemTestBoard.h"
#include "TurnSystem/TurnManager.h"
#include "Minigames/MinigameManager.h"
#include "Debug/TestMinigame.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerLeaveTest,
	"ChaosCarnival.Board.PlayerLeaves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * A player who leaves mid-game forfeits: the turn passes on if it was theirs, their later turns are skipped,
 * and the last player left wins. Before the first turn the board stops waiting for them.
 * Ready-ups and minigames stop waiting for them too, and their parked board pawn is removed.
 */
bool FPlayerLeaveTest::RunTest(const FString& Parameters)
{
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// During the match: four players, player 1 has item choice.
	{
		FItemTestBoard Board;
		if (!Board.Build(*this, 10, 4, {}))
		{
			Board.Destroy();
			return false;
		}
		ATurnManager* Manager = Board.Manager;

		// The active player leaves: the next player gets their turn straight away.
		Manager->HandlePlayerLeft(Board.Players[0]);
		TestTrue(TEXT("The leaving player is out of the match"), Manager->IsPlayerEliminated(0));
		TestNull(TEXT("The leaving player's seat no longer points at them"), Manager->GetBoardPlayerState(0));
		TestEqual(TEXT("The turn passes to player 2"), Board.ActivePlayer(), 1);
		TestEqual(TEXT("Player 2 starts with item choice"), Board.Phase(), ETurnPhase::ItemChoice);
		TestEqual(TEXT("Three players remain"), Manager->GetRemainingPlayerCount(), 3);
		TestEqual(TEXT("The other players keep their turn indices"), Board.States[1]->BoardPlayerIndex, 1);

		// Someone who is only watching leaves: nothing changes.
		auto* Watcher = Board.World->SpawnActor<AChaosCarnivalPlayerController>();
		Watcher->PlayerState = Board.World->SpawnActor<AChaosCarnivalPlayerState>();
		Manager->HandlePlayerLeft(Watcher);
		TestEqual(TEXT("A watcher leaving changes nobody's turn"), Board.ActivePlayer(), 1);
		TestEqual(TEXT("A watcher leaving removes nobody"), Manager->GetRemainingPlayerCount(), 3);

		// A player who isn't active leaves: their turn is skipped.
		Manager->HandlePlayerLeft(Board.Players[3]);
		TestEqual(TEXT("A non-active player leaving keeps the current turn"), Board.ActivePlayer(), 1);
		TestEqual(TEXT("A non-active player leaving keeps the phase"), Board.Phase(), ETurnPhase::ItemChoice);

		Board.FinishTurn(1);
		TestEqual(TEXT("Player 3's turn"), Board.ActivePlayer(), 2);
		Board.FinishTurn(2);
		TestEqual(TEXT("Player 4 was skipped and a new round started"), Manager->GetRoundNumber(), 2);
		TestEqual(TEXT("Player 1 is skipped in the new round"), Board.ActivePlayer(), 1);

		// Leaving down to one player: the last player standing wins.
		Manager->HandlePlayerLeft(Board.Players[2]);
		TestTrue(TEXT("The game ends when one player is left"), Manager->isGameOver());
		TestEqual(TEXT("The player who stayed wins"), Manager->GetLastPlayerStanding(), 1);

		// Leaving after the game is over changes nothing.
		Manager->HandlePlayerLeft(Board.Players[1]);
		TestTrue(TEXT("The game stays over"), Manager->isGameOver());

		Board.Destroy();
	}

	// Before the first turn: the board stops waiting for players who left.
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!TestNotNull(TEXT("Isolated test world"), World)) return false;

		ATurnManager* Manager = World->SpawnActor<ATurnManager>();
		Manager->StartTile = World->SpawnActor<AActor>();
		Manager->PlayerCount = 4;
		Manager->DispatchBeginPlay();

		auto MakePlayer = [World, &Spawn]()
		{
			auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
			PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
			PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
			return PC;
		};

		AChaosCarnivalPlayerController* First = MakePlayer();
		AChaosCarnivalPlayerController* Second = MakePlayer();
		Manager->RegisterPlayer(First);
		Manager->RegisterPlayer(Second);
		TestFalse(TEXT("The board waits for four players"), Manager->HasMatchStarted());

		// A registered player leaves: the others are renumbered and the board waits for one player fewer.
		Manager->HandlePlayerLeft(First);
		TestEqual(TEXT("The board now waits for three players"), Manager->GetPlayerCount(), 3);
		TestEqual(TEXT("The remaining player becomes player 1"),
			Second->GetPlayerState<AChaosCarnivalPlayerState>()->BoardPlayerIndex, 0);
		TestFalse(TEXT("Still waiting for players"), Manager->HasMatchStarted());

		// Someone who only watches leaves: still waiting for the same number of players.
		AChaosCarnivalPlayerController* Watcher = World->SpawnActor<AChaosCarnivalPlayerController>();
		Watcher->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
		Watcher->PlayerState->SetIsOnlyASpectator(true);
		Manager->HandlePlayerLeft(Watcher);
		TestEqual(TEXT("A watcher leaving doesn't change the player count"), Manager->GetPlayerCount(), 3);

		// An expected player who hadn't registered yet leaves (e.g. dropped while loading the board).
		AChaosCarnivalPlayerController* Dropped = World->SpawnActor<AChaosCarnivalPlayerController>();
		Dropped->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
		Manager->HandlePlayerLeft(Dropped);
		TestEqual(TEXT("The board now waits for two players"), Manager->GetPlayerCount(), 2);
		TestFalse(TEXT("One player registered is not enough"), Manager->HasMatchStarted());

		AChaosCarnivalPlayerController* Third = MakePlayer();
		Manager->RegisterPlayer(Third);
		TestTrue(TEXT("The game starts once everyone still here is registered"), Manager->HasMatchStarted());
		TestEqual(TEXT("The late player becomes player 2"),
			Third->GetPlayerState<AChaosCarnivalPlayerState>()->BoardPlayerIndex, 1);
		TestEqual(TEXT("Player 1 starts"), Manager->GetActivePlayerIndex(), 0);
		TestEqual(TEXT("Player 1 has item choice"), Manager->GetCurrentPhase(), ETurnPhase::ItemChoice);

		Manager->Destroy();
		World->DestroyWorld(false);
	}

	// Minigames: the ready-up and the minigame stop waiting for a player who left.
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!TestNotNull(TEXT("Isolated test world"), World)) return false;

		// GetPlayersInMatch reads the GameState's player list.
		AGameStateBase* GameState = World->SpawnActor<AGameStateBase>();
		World->SetGameState(GameState);

		AMinigameManager* Minigames = World->SpawnActor<AMinigameManager>();
		ATestMinigame* Minigame = World->SpawnActor<ATestMinigame>(FVector(0.f, 5000.f, 0.f), FRotator::ZeroRotator, Spawn);

		TArray<AChaosCarnivalPlayerState*> States;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			AChaosCarnivalPlayerState* PS = World->SpawnActor<AChaosCarnivalPlayerState>();
			// This world never initializes its actors, so add the PlayerStates to the list like a real match does.
			GameState->AddPlayerState(PS);
			States.Add(PS);
		}

		// Ready-up: two of three ready, then the third leaves.
		Minigames->ReadyUpMinigame = Minigame;
		Minigames->ReadyUpPlayerCount = 3;
		Minigames->SetPlayerReady(States[0]);
		Minigames->SetPlayerReady(States[1]);
		TestEqual(TEXT("Two of three are ready"), Minigames->GetReadyPlayerCount(), 2);

		Minigames->HandlePlayerLeft(States[2]);
		TestEqual(TEXT("The ready-up only waits for the players still here"), Minigames->GetReadyUpPlayerCount(), 2);
		TestEqual(TEXT("Everyone still here is ready"), Minigames->GetReadyPlayerCount(), Minigames->GetReadyUpPlayerCount());
		Minigames->ReadyUpMinigame = nullptr;

		// A minigame where player 1 is done and player 2 leaves: nobody is left to wait for.
		APawn* ParkedPawn = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
		FBoardPlayer& Parked = Minigames->BoardPlayers.AddDefaulted_GetRef();
		Parked.Player = States[1];
		Parked.BoardPawn = ParkedPawn;

		Minigames->CurrentMinigame = Minigame;
		Minigame->StartMinigame({States[0], States[1]});
		Minigame->MarkPlayerFinished(States[0]);
		TestTrue(TEXT("The minigame waits for player 2"), Minigame->IsRunning());

		Minigames->HandlePlayerLeft(States[1]);
		TestFalse(TEXT("The minigame finishes once everyone still in it is done"), Minigame->IsRunning());
		TestEqual(TEXT("Only the player who stayed gets a result"), Minigame->GetResults().Num(), 1);
		TestTrue(TEXT("The leaving player's parked board pawn is removed"),
			!IsValid(ParkedPawn) || ParkedPawn->IsActorBeingDestroyed());
		TestEqual(TEXT("Nobody comes back to the board for the leaving player"), Minigames->BoardPlayers.Num(), 0);

		Minigames->CurrentMinigame = nullptr;
		World->DestroyWorld(false);
	}

	return true;
}

#endif
