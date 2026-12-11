#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "CoreGlobals.h"
#include "Minigames/MinigameManager.h"
#include "Debug/TestMinigame.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "UI/TentCurtain/TentCurtainComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMinigameWatchersTest,
	"ChaosCarnival.Minigame.WatchersSeeTheMinigame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Players who are not in the minigame (a knocked-out player, a player who joined after the first turn) watch it
 * through the camera of a player who is. Their camera only moves while the curtain is closed, the server sends them
 * what is around the player they watch, they watch someone else if that player leaves, and they look at the board
 * again once the curtain has closed on the minigame.
 */
bool FMinigameWatchersTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
	World->InitializeActorsForPlay(FURL());
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// The timer manager only ticks once per frame, so count a new frame for every tick (as in MinigameCurtainTest).
	auto AdvanceTime = [World](float Seconds)
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(0.0f);
		++GFrameCounter;
		World->GetTimerManager().Tick(Seconds);
	};

	AMinigameManager* Manager = World->SpawnActor<AMinigameManager>();
	UTentCurtainComponent* Curtain = Manager ? Manager->GetCurtain() : nullptr;
	if (!TestNotNull(TEXT("MinigameManager has a curtain"), Curtain)) return false;
	Curtain->CloseTime = 0.5f;
	Curtain->OpenTime = 0.5f;
	Manager->NameHoldTime = 1.0f;
	Manager->FinishHoldTime = 1.0f;

	// No minigame level is streamed in here: the test minigame stands far from the board, like a loaded one.
	ATestMinigame* Minigame = World->SpawnActor<ATestMinigame>(FVector(0.f, 50000.f, 0.f), FRotator::ZeroRotator, Spawn);
	// It would use the GameMode's pawn, and this world has no GameMode.
	FObjectPropertyBase* PawnClass = FindFProperty<FObjectPropertyBase>(AMinigameBase::StaticClass(), TEXT("PawnClass"));
	if (!TestNotNull(TEXT("Minigame pawn class setting"), PawnClass)) return false;
	PawnClass->SetObjectPropertyValue_InContainer(Minigame, ACharacter::StaticClass());
	Manager->CurrentMinigame = Minigame;

	// These controllers have no local player, so they stand for players on other machines, as the server sees them.
	auto MakePlayer = [World, &Spawn](const FVector& BoardLocation, bool bWithPawn)
	{
		auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
		auto* PS = World->SpawnActor<AChaosCarnivalPlayerState>();
		PS->SetOwner(PC);
		PC->PlayerState = PS;
		if (bWithPawn)
		{
			PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), BoardLocation, FRotator::ZeroRotator, Spawn));
		}
		return PC;
	};

	// Two players play the minigame.
	AChaosCarnivalPlayerController* First = MakePlayer(FVector(0.f, 0.f, 0.f), true);
	AChaosCarnivalPlayerController* Second = MakePlayer(FVector(200.f, 0.f, 0.f), true);
	APawn* FirstBoardPawn = First->GetPawn();
	APawn* SecondBoardPawn = Second->GetPawn();
	auto* FirstState = First->GetPlayerState<AChaosCarnivalPlayerState>();
	auto* SecondState = Second->GetPlayerState<AChaosCarnivalPlayerState>();

	// Knocked out: they keep their pawn on the board (ATurnManager::EliminatePlayer marks them as a spectator).
	AChaosCarnivalPlayerController* KnockedOut = MakePlayer(FVector(400.f, 0.f, 0.f), true);
	KnockedOut->PlayerState->SetIsSpectator(true);
	APawn* KnockedOutPawn = KnockedOut->GetPawn();

	// Joined after the first turn: no pawn, only a spectator camera above the board (the GameMode's StartSpectatingOnly).
	const FVector SpectatorCamera(600.f, 0.f, 300.f);
	AChaosCarnivalPlayerController* Spectator = MakePlayer(FVector::ZeroVector, false);
	Spectator->StartSpectatingOnly();
	Spectator->SetInitialLocationAndRotation(SpectatorCamera, FRotator::ZeroRotator);

	// Where the server sees a player, which decides what it sends them.
	auto SeenAt = [](const APlayerController* Controller)
	{
		FVector Location;
		FRotator Rotation;
		Controller->GetPlayerViewPoint(Location, Rotation);
		return Location;
	};

	TestTrue(TEXT("Before the minigame, the knocked-out player looks at their own pawn"),
		KnockedOut->GetViewTarget() == KnockedOutPawn);
	TestTrue(TEXT("Before the minigame, the spectator looks through their spectator camera"),
		Spectator->GetViewTarget() == Spectator);
	TestEqual(TEXT("The server sees the spectator at their spectator camera"), SeenAt(Spectator), SpectatorCamera);

	// Into the minigame. The curtain closes as the level starts loading, like StartRandomMinigame does.
	Curtain->Close(FText::GetEmpty());
	Manager->StartMinigameBehindCurtain({FirstState, SecondState});
	TestTrue(TEXT("While the curtain closes, the knocked-out player still looks at the board"),
		KnockedOut->GetViewTarget() == KnockedOutPawn);

	AdvanceTime(0.6f);
	APawn* Watched = First->GetPawn();
	if (!TestTrue(TEXT("Behind the closed curtain, player 1 is in the minigame"), Watched && Watched != FirstBoardPawn))
	{
		World->DestroyWorld(false);
		return false;
	}
	TestTrue(TEXT("The curtain is still closed"), Curtain->IsClosed());
	TestTrue(TEXT("The knocked-out player watches player 1"), KnockedOut->GetViewTarget() == Watched);
	TestTrue(TEXT("The spectator watches player 1"), Spectator->GetViewTarget() == Watched);
	TestTrue(TEXT("The knocked-out player's pawn stays on the board"), KnockedOut->GetPawn() == KnockedOutPawn);
	TestTrue(TEXT("Players in the minigame look through their own pawn"), Second->GetViewTarget() == Second->GetPawn());
	TestEqual(TEXT("The server sends the knocked-out player what is around player 1"),
		SeenAt(KnockedOut), Watched->GetActorLocation());
	TestEqual(TEXT("The server sends the spectator what is around player 1"),
		SeenAt(Spectator), Watched->GetActorLocation());
	TestEqual(TEXT("Only the players who are not in the minigame watch it"), Manager->Watchers.Num(), 2);

	AdvanceTime(1.1f);
	AdvanceTime(0.6f);
	TestTrue(TEXT("The minigame runs once the curtain is open"), Minigame->IsRunning());

	// Player 1 leaves. The engine removes their pawn first, then the GameMode's Logout tells the MinigameManager.
	Watched->Destroy();
	Manager->HandlePlayerLeft(FirstState);
	APawn* SecondMinigamePawn = Second->GetPawn();
	TestTrue(TEXT("Player 2 is still in the minigame"), Minigame->IsRunning() && SecondMinigamePawn != SecondBoardPawn);
	TestTrue(TEXT("The knocked-out player now watches player 2"), KnockedOut->GetViewTarget() == SecondMinigamePawn);
	TestTrue(TEXT("The spectator now watches player 2"), Spectator->GetViewTarget() == SecondMinigamePawn);

	// Back to the board.
	Minigame->FinishMinigame();
	AdvanceTime(1.1f);
	TestTrue(TEXT("The curtain closes on the minigame"), Curtain->IsClosed());
	TestTrue(TEXT("The watchers watch until the curtain has closed"), KnockedOut->GetViewTarget() == SecondMinigamePawn);

	AdvanceTime(0.6f);
	TestTrue(TEXT("Behind the closed curtain, player 2 is back on the board"), Second->GetPawn() == SecondBoardPawn);
	TestTrue(TEXT("The knocked-out player looks at their own pawn again"), KnockedOut->GetViewTarget() == KnockedOutPawn);
	TestTrue(TEXT("The spectator looks through their spectator camera again"), Spectator->GetViewTarget() == Spectator);
	TestEqual(TEXT("The server sees the spectator at their spectator camera again"), SeenAt(Spectator), SpectatorCamera);
	TestEqual(TEXT("Nobody is watching any more"), Manager->Watchers.Num(), 0);

	World->DestroyWorld(false);
	return true;
}

#endif
