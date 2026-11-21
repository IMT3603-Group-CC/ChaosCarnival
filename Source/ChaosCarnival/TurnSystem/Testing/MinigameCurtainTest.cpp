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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMinigameCurtainTest,
	"ChaosCarnival.Minigame.CurtainHidesTheJump",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Players only move between the board and the minigame while the curtain is closed. The minigame's clock starts once
 * the curtain has opened on it, and the turn only goes on once the curtain has opened on the board again.
 */
bool FMinigameCurtainTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
	World->InitializeActorsForPlay(FURL());
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// The timer manager only ticks once per frame, so count a new frame for every tick. Timers set between ticks only
	// start counting at the end of the next tick, so tick once without time first, like the start of a game frame.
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

	// No minigame level is streamed in here: the test minigame stands in the test world.
	ATestMinigame* Minigame = World->SpawnActor<ATestMinigame>(FVector(0.f, 5000.f, 0.f), FRotator::ZeroRotator, Spawn);
	// It would use the GameMode's pawn, and this world has no GameMode.
	FObjectPropertyBase* PawnClass = FindFProperty<FObjectPropertyBase>(AMinigameBase::StaticClass(), TEXT("PawnClass"));
	if (!TestNotNull(TEXT("Minigame pawn class setting"), PawnClass)) return false;
	PawnClass->SetObjectPropertyValue_InContainer(Minigame, ACharacter::StaticClass());
	Manager->CurrentMinigame = Minigame;

	TArray<AChaosCarnivalPlayerController*> Controllers;
	TArray<APawn*> BoardPawns;
	TArray<AChaosCarnivalPlayerState*> Players;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
		auto* PS = World->SpawnActor<AChaosCarnivalPlayerState>();
		PS->SetOwner(PC);
		PC->PlayerState = PS;
		APawn* BoardPawn = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(Index * 200.f, 0.f, 0.f), FRotator::ZeroRotator, Spawn);
		PC->Possess(BoardPawn);
		Controllers.Add(PC);
		BoardPawns.Add(BoardPawn);
		Players.Add(PS);
	}
	auto OnBoard = [&]() { return Controllers[0]->GetPawn() == BoardPawns[0] && Controllers[1]->GetPawn() == BoardPawns[1]; };
	auto InMinigame = [&]()
	{
		for (int32 Index = 0; Index < Controllers.Num(); ++Index)
		{
			const APawn* Pawn = Controllers[Index]->GetPawn();
			if (!Pawn || Pawn == BoardPawns[Index]) return false;
		}
		return true;
	};

	// Into the minigame. The curtain closes as the level starts loading, like StartRandomMinigame does.
	Curtain->Close(FText::GetEmpty());
	Manager->StartMinigameBehindCurtain(Players);
	TestTrue(TEXT("The curtain closes for the minigame"), Curtain->IsClosed());
	TestTrue(TEXT("Players stay on the board while it closes"), OnBoard());

	AdvanceTime(0.6f);
	TestTrue(TEXT("Behind the closed curtain, players are moved into the minigame"), InMinigame());
	TestTrue(TEXT("The curtain stays closed while the name shows"), Curtain->IsClosed());
	TestFalse(TEXT("The minigame's clock does not run behind the curtain"), Minigame->IsRunning());

	AdvanceTime(1.1f);
	TestFalse(TEXT("After the name, the curtain opens"), Curtain->IsClosed());
	TestFalse(TEXT("The minigame waits while the curtain opens"), Minigame->IsRunning());

	AdvanceTime(0.6f);
	TestTrue(TEXT("The minigame starts once the curtain is open"), Minigame->IsRunning());

	// Back to the board. This spare actor destroys itself when OnMinigameEnded fires, to see when the turn may go on.
	AActor* EndedProbe = World->SpawnActor<AActor>();
	FScriptDelegate Ended;
	Ended.BindUFunction(EndedProbe, TEXT("K2_DestroyActor"));
	Manager->OnMinigameEnded.Add(Ended);

	Minigame->FinishMinigame();
	TestFalse(TEXT("The end of the minigame stays on screen for a moment"), Curtain->IsClosed());

	AdvanceTime(1.1f);
	TestTrue(TEXT("Then the curtain closes"), Curtain->IsClosed());
	TestTrue(TEXT("Players stay in the minigame while it closes"), InMinigame());

	AdvanceTime(0.6f);
	TestTrue(TEXT("Behind the closed curtain, players are back on the board"), OnBoard());
	TestFalse(TEXT("The curtain opens on the board"), Curtain->IsClosed());
	TestTrue(TEXT("The turn waits while the curtain opens"), IsValid(EndedProbe));

	AdvanceTime(0.6f);
	TestFalse(TEXT("The turn goes on once the curtain is open"), IsValid(EndedProbe));

	World->DestroyWorld(false);
	return true;
}

#endif
