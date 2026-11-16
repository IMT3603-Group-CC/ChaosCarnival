#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Movement/SlotMachine/SlotSpinState.h"
#include "Engine/World.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlotSpinSyncTest,
	"ChaosCarnival.SlotMachine.SpinSync",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	constexpr float PositionTolerance = 1.e-3f;

	/** How far apart two strip positions are on a strip of NumSymbols (0 when they show the same spot). */
	float StripDistance(float A, float B, int32 NumSymbols)
	{
		const float Difference = FMath::Abs(A - B);
		return FMath::Min(Difference, NumSymbols - Difference);
	}
}

/**
 * The replicated slot spin: the server's spin is written to the game state with a new SpinId and the server's
 * symbols, client copies play the same reel animation from it (also when they join late or mid-spin),
 * and client copies never roll, never choose and never change the game state.
 * Client copies are simulated with bActAsClientForTests in one standalone world; no level or network needed.
 */
bool FSlotSpinSyncTest::RunTest(const FString& Parameters)
{
	// Reel motion is a pure function of time, so every machine computes the same positions.
	{
		constexpr int32 N = 12;
		const FSlotReelMotion Motion = FSlotReelMotion::Make(3.25f, 18.f, 1.5f, 5, 1, N, 0);
		const int32 WantedRow = ((1 - 5) % N + N) % N;
		TestEqual(TEXT("Starts where the strip was"), Motion.Evaluate(0.f, N), 3.25f, PositionTolerance);
		TestTrue(TEXT("Ends on the rolled row"), StripDistance(Motion.Evaluate(Motion.GetEndTime(), N), WantedRow, N) < PositionTolerance);
		TestTrue(TEXT("Stays on the rolled row long after"), StripDistance(Motion.Evaluate(1000.f, N), WantedRow, N) < PositionTolerance);
		TestTrue(TEXT("No jump when the reel starts slowing down"),
			StripDistance(Motion.Evaluate(Motion.StopTime - 0.001f, N), Motion.Evaluate(Motion.StopTime + 0.001f, N), N) < 0.1f);
		TestTrue(TEXT("Slows down over at least two symbols"), Motion.TargetPosition - Motion.StopPosition >= 2.f);

		const FSlotReelMotion Again = FSlotReelMotion::Make(3.25f, 18.f, 1.5f, 5, 1, N, 0);
		bool bSamePositions = true;
		for (float Time = 0.f; Time < Motion.GetEndTime() + 0.5f; Time += 0.37f)
		{
			bSamePositions &= Motion.Evaluate(Time, N) == Again.Evaluate(Time, N);
		}
		TestTrue(TEXT("The same spin state gives the same motion"), bSamePositions);

		const FSlotReelMotion Still = FSlotReelMotion::Make(4.f, 18.f, 1.5f, INDEX_NONE, 1, N, 0);
		TestEqual(TEXT("A reel without a roll stays still"), Still.Evaluate(2.f, N), 4.f, PositionTolerance);
	}

	UClass* SlotClass = LoadClass<AActor>(nullptr, TEXT("/Game/Casino_Free/Actors/SlotMachine_logic.SlotMachine_logic_C"));
	if (!TestNotNull(TEXT("Existing slot machine Blueprint"), SlotClass))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World))
	{
		return false;
	}

	auto RunScenario = [&]()
	{
		// This isolated world has no GameMode to initialize actor script dispatch.
		FEditorScriptExecutionGuard ScriptGuard;

		AChaosCarnivalGameState* GameState = World->SpawnActor<AChaosCarnivalGameState>();
		World->SetGameState(GameState);

		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto SpawnMachine = [&](bool bClientCopy, float OffsetY) -> USlotMachineMechanic*
		{
			AActor* Actor = World->SpawnActor<AActor>(SlotClass, FVector(0.f, OffsetY, 0.f), FRotator::ZeroRotator, Spawn);
			USlotMachineMechanic* Machine = Actor ? Actor->FindComponentByClass<USlotMachineMechanic>() : nullptr;
			if (Machine)
			{
				Machine->bActAsClientForTests = bClientCopy;
				Actor->DispatchBeginPlay();
			}
			return Machine;
		};
		auto MaxReelDifference = [](const USlotMachineMechanic* A, const USlotMachineMechanic* B)
		{
			float MaxDifference = 0.f;
			const int32 N = FMath::Max(1, A->SymbolsPerReel);
			for (int32 Reel = 0; Reel < A->ReelRuntime.Num() && Reel < B->ReelRuntime.Num(); ++Reel)
			{
				MaxDifference = FMath::Max(MaxDifference, StripDistance(A->ReelRuntime[Reel].Position, B->ReelRuntime[Reel].Position, N));
			}
			return MaxDifference;
		};
		// The test world does not tick, so move its clock with the ticks (GetServerWorldTimeSeconds reads it).
		auto TickMachines = [&](const TArray<USlotMachineMechanic*>& Machines, float DeltaTime)
		{
			for (USlotMachineMechanic* Machine : Machines)
			{
				Machine->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
			}
			World->TimeSeconds += DeltaTime;
		};

		USlotMachineMechanic* Server = SpawnMachine(false, 0.f);
		USlotMachineMechanic* Client = SpawnMachine(true, 3000.f);
		if (!TestNotNull(TEXT("Server copy"), Server) || !TestNotNull(TEXT("Client copy"), Client))
		{
			return;
		}
		const int32 NumReels = Server->ReelRuntime.Num();
		const int32 N = FMath::Max(1, Server->SymbolsPerReel);
		if (!TestTrue(TEXT("Both copies have the same reels"), NumReels > 0 && Client->ReelRuntime.Num() == NumReels))
		{
			return;
		}

		// Clients never roll.
		TestFalse(TEXT("A client copy cannot spin"), Client->Spin());
		TestEqual(TEXT("A client's spin attempt publishes nothing"), GameState->GetSlotSpinState().SpinId, 0);
		TestFalse(TEXT("A client's spin attempt does not start its reels"), Client->IsSpinning());

		// The server's spin goes to the game state.
		if (!TestTrue(TEXT("The server spins"), Server->Spin()))
		{
			return;
		}
		{
			const FSlotSpinState& Published = GameState->GetSlotSpinState();
			TestEqual(TEXT("A spin bumps the SpinId"), Published.SpinId, 1);
			TestTrue(TEXT("The game state holds the server's symbols"), Published.RolledSymbols == Server->GetRolledSymbols());
			TestEqual(TEXT("One rolled row per reel"), Published.RolledRows.Num(), NumReels);
			TestEqual(TEXT("One speed per reel"), Published.ReelSpeeds.Num(), NumReels);
			TestEqual(TEXT("One start position per reel"), Published.ReelStartPositions.Num(), NumReels);
			TestFalse(TEXT("No value is awaited while the reels turn"), Published.bAwaitingChoice);
		}

		// The client copy plays the same spin.
		TestTrue(TEXT("The client copy starts spinning"), Client->IsSpinning());
		TestTrue(TEXT("The client shows the server's symbols"), Client->GetRolledSymbols() == Server->GetRolledSymbols());
		TestFalse(TEXT("A client cannot start its own spin meanwhile"), Client->Spin());

		float LargestDifference = 0.f;
		for (int32 Tick = 0; Tick < 400 && (Server->IsSpinning() || Client->IsSpinning()); ++Tick)
		{
			TickMachines({ Server, Client }, 0.05f);
			LargestDifference = FMath::Max(LargestDifference, MaxReelDifference(Server, Client));
		}
		TestFalse(TEXT("The server's reels stop"), Server->IsSpinning());
		TestFalse(TEXT("The client's reels stop"), Client->IsSpinning());
		TestTrue(TEXT("Both copies show the same reel positions throughout"), LargestDifference < PositionTolerance);

		bool bOnRolledRows = true;
		for (int32 Reel = 0; Reel < NumReels; ++Reel)
		{
			const int32 WantedRow = ((Server->MiddleRowAtRest - Server->GetSpinState().RolledRows[Reel]) % N + N) % N;
			bOnRolledRows &= StripDistance(Client->ReelRuntime[Reel].Position, WantedRow, N) < PositionTolerance;
		}
		TestTrue(TEXT("The client's reels stop on the server's symbols"), bOnRolledRows);

		// Only the server waits for and takes the choice.
		TestTrue(TEXT("The server waits for a value"), Server->IsAwaitingChoice());
		TestTrue(TEXT("The game state says a value is awaited"), GameState->GetSlotSpinState().bAwaitingChoice);
		TestTrue(TEXT("The client mirrors that"), Client->IsAwaitingChoice());
		TestFalse(TEXT("A client copy cannot choose"), Client->ChooseMove(0));
		TestTrue(TEXT("The client's attempt changes nothing"),
			Server->IsAwaitingChoice() && GameState->GetSlotSpinState().bAwaitingChoice);

		// A player who joins after the spin sees the final symbols at once.
		World->TimeSeconds += 30.0;
		USlotMachineMechanic* LateClient = SpawnMachine(true, 6000.f);
		if (TestNotNull(TEXT("Late client copy"), LateClient))
		{
			TestFalse(TEXT("A late joiner does not replay the spin"), LateClient->IsSpinning());
			TestTrue(TEXT("A late joiner shows the final symbols"), MaxReelDifference(Server, LateClient) < PositionTolerance);
			TestTrue(TEXT("A late joiner sees that a value is awaited"), LateClient->IsAwaitingChoice());
		}

		TestTrue(TEXT("The server takes the choice"), Server->ChooseMove(0));
		TestFalse(TEXT("The game state no longer awaits a value"), GameState->GetSlotSpinState().bAwaitingChoice);
		TestFalse(TEXT("The client mirrors that"), Client->IsAwaitingChoice());

		// A player who joins halfway through a spin catches up with it.
		if (!TestTrue(TEXT("The server spins again"), Server->Spin()))
		{
			return;
		}
		TestEqual(TEXT("The second spin has the next SpinId"), GameState->GetSlotSpinState().SpinId, 2);
		for (int32 Tick = 0; Tick < 20; ++Tick)
		{
			TickMachines({ Server, Client, LateClient }, 0.05f);
		}
		USlotMachineMechanic* MidClient = SpawnMachine(true, 9000.f);
		if (TestNotNull(TEXT("Mid-spin client copy"), MidClient))
		{
			TestTrue(TEXT("A player joining mid-spin sees the reels turning"), MidClient->IsSpinning());
			TestTrue(TEXT("...at the same point as the server"), MaxReelDifference(Server, MidClient) < 0.01f);

			for (int32 Tick = 0; Tick < 400 && Server->IsSpinning(); ++Tick)
			{
				TickMachines({ Server, Client, LateClient, MidClient }, 0.05f);
			}
			for (int32 Tick = 0; Tick < 10; ++Tick)
			{
				TickMachines({ Client, LateClient, MidClient }, 0.05f);
			}
			TestTrue(TEXT("Every copy stops on the second spin's symbols"),
				MaxReelDifference(Server, Client) < PositionTolerance
				&& MaxReelDifference(Server, LateClient) < PositionTolerance
				&& MaxReelDifference(Server, MidClient) < PositionTolerance);
		}
	};

	RunScenario();
	World->DestroyWorld(false);
	return true;
}

#endif
