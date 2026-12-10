#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "CoreGlobals.h"
#include "Debug/TestMinigame.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMinigameCountdownTest,
	"ChaosCarnival.Minigame.CountdownBeforeGo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * A minigame with a Start Countdown Time counts down before it runs: scores don't count and the time limit waits
 * until GO. It can be finished during the countdown, and it finishes when everyone leaves before GO, so the board
 * gets the players back. Without a countdown it runs straight away, like every minigame did before.
 */
bool FMinigameCountdownTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
	World->InitializeActorsForPlay(FURL());

	// The timer manager only ticks once per frame, so count a new frame for every tick. Timers set between ticks only
	// start counting at the end of the next tick, so tick once without time first, like the start of a game frame.
	auto AdvanceTime = [World](float Seconds)
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(0.0f);
		++GFrameCounter;
		World->GetTimerManager().Tick(Seconds);
	};

	// The setting is protected, because only a minigame's own defaults or the level should change it.
	FFloatProperty* CountdownSetting = FindFProperty<FFloatProperty>(AMinigameBase::StaticClass(), TEXT("StartCountdownTime"));
	if (!TestNotNull(TEXT("Start Countdown Time setting"), CountdownSetting)) return false;

	auto SpawnMinigame = [World, CountdownSetting](float CountdownTime)
	{
		ATestMinigame* Minigame = World->SpawnActor<ATestMinigame>();
		CountdownSetting->SetPropertyValue_InContainer(Minigame, CountdownTime);
		return Minigame;
	};

	// Spare actors stand in for listeners. SetActorTickInterval takes a float, so it keeps the seconds that
	// OnCountdownStarted sends. K2_DestroyActor shows that OnFinished fired, like in the curtain test.
	auto ListenForCountdown = [World](AMinigameBase* Minigame)
	{
		AActor* Probe = World->SpawnActor<AActor>();
		FScriptDelegate Listener;
		Listener.BindUFunction(Probe, TEXT("SetActorTickInterval"));
		Minigame->OnCountdownStarted.Add(Listener);
		return Probe;
	};
	auto ListenForFinish = [World](AMinigameBase* Minigame)
	{
		AActor* Probe = World->SpawnActor<AActor>();
		FScriptDelegate Listener;
		Listener.BindUFunction(Probe, TEXT("K2_DestroyActor"));
		Minigame->OnFinished.Add(Listener);
		return Probe;
	};

	TArray<AChaosCarnivalPlayerState*> Players;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Players.Add(World->SpawnActor<AChaosCarnivalPlayerState>());
	}

	// A 3 second countdown, then the 30 second time limit from GO.
	{
		ATestMinigame* Minigame = SpawnMinigame(3.f);
		AActor* CountdownProbe = ListenForCountdown(Minigame);
		AActor* FinishProbe = ListenForFinish(Minigame);

		Minigame->StartMinigame(Players);
		TestTrue(TEXT("The minigame counts down first"), Minigame->IsCountingDown());
		TestFalse(TEXT("It is not running during the countdown"), Minigame->IsRunning());
		TestEqual(TEXT("The clock is told how long until GO"), CountdownProbe->GetActorTickInterval(), 3.f);
		TestEqual(TEXT("The players are set for the countdown"), Minigame->GetPlayers().Num(), 2);
		TestEqual(TEXT("No time limit is counting yet"), Minigame->GetTimeRemaining(), 0.f);

		Minigame->SetScore(Players[0], 5.f);
		TestEqual(TEXT("Scores don't count before GO"), Minigame->GetScore(Players[0]), 0.f);

		Minigame->StartMinigame({Players[0]});
		TestEqual(TEXT("A second start during the countdown is rejected"), Minigame->GetPlayers().Num(), 2);

		AdvanceTime(2.9f);
		TestTrue(TEXT("Still counting down just before GO"), Minigame->IsCountingDown());

		AdvanceTime(0.2f);
		TestFalse(TEXT("GO ends the countdown"), Minigame->IsCountingDown());
		TestTrue(TEXT("At GO the minigame runs"), Minigame->IsRunning());
		TestEqual(TEXT("The time limit counts from GO"), Minigame->GetTimeRemaining(), 30.f, 0.01f);

		// 33 seconds after the start: a time limit that had counted during the countdown would have ended it.
		AdvanceTime(29.9f);
		TestTrue(TEXT("The countdown does not use up the time limit"), Minigame->IsRunning());

		AdvanceTime(0.2f);
		TestFalse(TEXT("The time limit ends it 30 seconds after GO"), Minigame->IsRunning());
		TestFalse(TEXT("It tells the board it finished"), IsValid(FinishProbe));
	}

	// Finished during the countdown, for example by the minigame itself.
	{
		ATestMinigame* Minigame = SpawnMinigame(3.f);
		AActor* FinishProbe = ListenForFinish(Minigame);

		Minigame->StartMinigame(Players);
		Minigame->FinishMinigame();
		TestFalse(TEXT("FinishMinigame ends the countdown"), Minigame->IsCountingDown());
		TestFalse(TEXT("FinishMinigame during the countdown tells the board"), IsValid(FinishProbe));

		AdvanceTime(3.1f);
		TestFalse(TEXT("A minigame finished during the countdown never reaches GO"), Minigame->IsRunning());
	}

	// Everyone leaves during the countdown.
	{
		ATestMinigame* Minigame = SpawnMinigame(3.f);
		AActor* FinishProbe = ListenForFinish(Minigame);

		Minigame->StartMinigame(Players);
		Minigame->RemovePlayer(Players[0]);
		TestTrue(TEXT("One player left before GO: the countdown goes on"), Minigame->IsCountingDown());
		TestEqual(TEXT("The player who left is out"), Minigame->GetPlayers().Num(), 1);

		Minigame->RemovePlayer(Players[1]);
		TestFalse(TEXT("Everyone left before GO: the countdown stops"), Minigame->IsCountingDown());
		TestFalse(TEXT("Everyone left before GO: it tells the board it finished"), IsValid(FinishProbe));
		TestEqual(TEXT("Nobody gets a result"), Minigame->GetResults().Num(), 0);

		AdvanceTime(3.1f);
		TestFalse(TEXT("A minigame everyone left never reaches GO"), Minigame->IsRunning());
	}

	// No countdown, the default: it runs straight away, like before.
	{
		ATestMinigame* Minigame = World->SpawnActor<ATestMinigame>();
		AActor* CountdownProbe = ListenForCountdown(Minigame);

		Minigame->StartMinigame(Players);
		TestTrue(TEXT("Without a countdown it runs straight away"), Minigame->IsRunning());
		TestFalse(TEXT("Without a countdown it never counts down"), Minigame->IsCountingDown());
		TestEqual(TEXT("Without a countdown the clock is told nothing"), CountdownProbe->GetActorTickInterval(), 0.f);
		TestEqual(TEXT("Without a countdown the time limit starts straight away"), Minigame->GetTimeRemaining(), 30.f, 0.01f);
	}

	World->DestroyWorld(false);
	return true;
}

#endif
