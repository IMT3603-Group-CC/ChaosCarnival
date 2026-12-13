#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "TurnSystem/SlotChoiceTypes.h"
#include "TurnSystem/Testing/TurnSystemKeyTester.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "UI/Panels/Action/ActionPanelWidget.h"
#include "UI/Panels/Action/SlotChoiceButtonWidget.h"
#include "UI/Panels/Action/SlotChoicePanelWidget.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/Script.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlotValueChoiceTest,
	"ChaosCarnival.Board.SlotValueChoice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	/**
	 * The rule the Blueprint editor uses to list a parent function under Add Event:
	 * an overridable, non-static, non-const event without return value or output parameters.
	 */
	bool CanBePlacedAsEvent(const UFunction* Function)
	{
		if (!Function || !Function->HasAnyFunctionFlags(FUNC_BlueprintEvent)
			|| Function->HasAnyFunctionFlags(FUNC_Static | FUNC_Const))
		{
			return false;
		}
		for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			const bool bReturn = It->HasAnyPropertyFlags(CPF_ReturnParm);
			const bool bOutput = It->HasAnyPropertyFlags(CPF_OutParm)
				&& !It->HasAnyPropertyFlags(CPF_ReferenceParm) && !It->HasAnyPropertyFlags(CPF_ConstParm);
			if (bReturn || bOutput)
			{
				return false;
			}
		}
		return true;
	}

	/** The test world does not tick, so tick the slot machine until its reels stop. */
	void TickUntilReelsStop(USlotMachineMechanic* SlotMachine)
	{
		for (int32 Tick = 0; Tick < 60 && SlotMachine->IsSpinning(); ++Tick)
		{
			SlotMachine->TickComponent(0.5f, LEVELTICK_All, nullptr);
		}
	}
}

/**
 * Turn action requests and the networked slot value choice: options built from the spin, offered only to the
 * spinning player, ChooseSlotValue validation, closing the offer when the turn ends early, the key tester,
 * and the countdown that ends the turn by itself after the move.
 * Runs in an isolated world with the real slot machine Blueprint, no level needed.
 */
bool FSlotValueChoiceTest::RunTest(const FString& Parameters)
{
	// Options from a spin result.
	{
		const TArray<FSlotChoiceOption> Options = FSlotChoiceOptions::MakeOptions(
			{ ESlotSymbol::Apple, ESlotSymbol::Seven, ESlotSymbol::Grape }, { 1, 7 });
		if (TestEqual(TEXT("One option per reel"), Options.Num(), 3))
		{
			TestEqual(TEXT("Reel index follows the reels"), Options[2].ReelIndex, 2);
			TestEqual(TEXT("Symbol is kept for icons"), Options[1].Symbol, ESlotSymbol::Seven);
			TestEqual(TEXT("Value is the rolled value"), Options[1].Value, 7);
			TestEqual(TEXT("A reel without a rolled value uses the symbol table"),
				Options[2].Value, USlotSymbolLibrary::GetStepValue(ESlotSymbol::Grape));
			TestEqual(TEXT("Symbol name for the button"), Options[0].SymbolName.ToString(), FString(TEXT("Apple")));
		}
	}

	// Jackpots from a spin result.
	{
		using enum ESlotSymbol;
		TestEqual(TEXT("All different is no jackpot"), USlotSymbolLibrary::GetJackpot({ Apple, Lemon, Grape, Seven }), ESlotJackpot::None);
		TestEqual(TEXT("A pair is no jackpot"), USlotSymbolLibrary::GetJackpot({ Apple, Apple, Grape, Seven }), ESlotJackpot::None);
		TestEqual(TEXT("Two pairs is no jackpot"), USlotSymbolLibrary::GetJackpot({ Apple, Apple, Grape, Grape }), ESlotJackpot::None);
		TestEqual(TEXT("Three equal on any reels"), USlotSymbolLibrary::GetJackpot({ Seven, Lemon, Seven, Seven }), ESlotJackpot::ThreeOfAKind);
		TestEqual(TEXT("Four equal"), USlotSymbolLibrary::GetJackpot({ Clover, Clover, Clover, Clover }), ESlotJackpot::FourOfAKind);
		TestEqual(TEXT("None never matches"), USlotSymbolLibrary::GetJackpot({ None, None, None, None }), ESlotJackpot::None);

		const TArray<FSlotChoiceOption> Options = FSlotChoiceOptions::MakeJackpotOptions({ 1, 2, 3 });
		if (TestEqual(TEXT("One jackpot option per move"), Options.Num(), 3))
		{
			TestEqual(TEXT("Jackpot option index is its position"), Options[2].ReelIndex, 2);
			TestEqual(TEXT("Jackpot option keeps its move"), Options[2].Value, 3);
			TestTrue(TEXT("Jackpot option is marked"), Options[0].bJackpot && Options[0].Symbol == ESlotSymbol::None);
		}
	}

	// The designer events can be added from the Widget Blueprint graph's Add Event menu.
	TestTrue(TEXT("Slot choice button On Option Set is an event"),
		CanBePlacedAsEvent(USlotChoiceButtonWidget::StaticClass()->FindFunctionByName(TEXT("OnOptionSet"))));
	TestTrue(TEXT("Slot choice panel On Options Shown is an event"),
		CanBePlacedAsEvent(USlotChoicePanelWidget::StaticClass()->FindFunctionByName(TEXT("OnOptionsShown"))));
	TestTrue(TEXT("Action panel On Action State Changed is an event"),
		CanBePlacedAsEvent(UActionPanelWidget::StaticClass()->FindFunctionByName(TEXT("OnActionStateChanged"))));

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

		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AActor* SlotActor = World->SpawnActor<AActor>(SlotClass, FVector(0, 3000, 0), FRotator::ZeroRotator, Spawn);
		SlotActor->DispatchBeginPlay();

		// Movement after the choice only needs a start tile; the world does not tick, so nobody actually walks.
		AActor* StartTile = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn);

		ATurnManager* Manager = World->SpawnActor<ATurnManager>();
		Manager->PlayerCount = 4;
		Manager->StartTile = StartTile;
		Manager->SlotMachineActor = SlotActor;
		Manager->DispatchBeginPlay();
		if (!TestTrue(TEXT("Slot machine connects to the TurnManager"), Manager->HasSlotMachine()))
		{
			return;
		}
		USlotMachineMechanic* SlotMachine = Manager->SlotMachine;
		TestFalse(TEXT("UMG slot choice turns the built-in prompt off"), SlotMachine->GetShowChoicePrompt());

		TArray<AChaosCarnivalPlayerController*> Players;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
			PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
			PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
			Manager->RegisterPlayer(PC);
			Players.Add(PC);
		}
		if (!TestEqual(TEXT("Four players start the turn"), Manager->CurrentPhase, ETurnPhase::ItemChoice))
		{
			return;
		}

		// Turn actions use the caller's own board index on the server.
		Players[1]->ServerRequestSkipItem();
		TestEqual(TEXT("Another player cannot skip for the active player"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
		Players[0]->ServerRequestSpin();
		TestEqual(TEXT("Spin is rejected during the item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
		Players[0]->RequestSkipItem();
		TestEqual(TEXT("Active player skips their item"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);
		Players[1]->ServerRequestSpin();
		TestEqual(TEXT("Another player cannot spin"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);
		Players[0]->RequestSpin();
		TestEqual(TEXT("Active player spins"), Manager->CurrentPhase, ETurnPhase::WaitingForSlotResult);

		TestFalse(TEXT("No offer while the reels turn"), Players[0]->HasPendingSlotChoices());
		TickUntilReelsStop(SlotMachine);
		// The values the player can pick: one per reel, or 1-10 if the spin happened to be three of a kind.
		const TArray<int32> Values = SlotMachine->GetMoveOptions();
		if (!TestTrue(TEXT("The reels stopped on values"), !SlotMachine->IsSpinning() && !Values.IsEmpty()))
		{
			return;
		}
		TestTrue(TEXT("The machine waits for a value"), SlotMachine->IsAwaitingChoice());
		TestTrue(TEXT("The spinning player is offered the values"), Players[0]->HasPendingSlotChoices());
		TestFalse(TEXT("Other players are not offered anything"), Players[1]->HasPendingSlotChoices());

		const TArray<FSlotChoiceOption>& Offered = Players[0]->GetPendingSlotChoices();
		if (TestEqual(TEXT("One offered value per option"), Offered.Num(), Values.Num()))
		{
			for (int32 Option = 0; Option < Values.Num(); ++Option)
			{
				TestEqual(*FString::Printf(TEXT("Offered option %d"), Option + 1), Offered[Option].ReelIndex, Option);
				TestEqual(*FString::Printf(TEXT("Offered value %d matches the spin"), Option + 1), Offered[Option].Value, Values[Option]);
			}
		}

		// Validation: everything but the active player's answer to this offer is rejected.
		const int32 RequestId = Manager->SlotChoiceRequestId;
		const int32 ChosenReel = Values.Num() - 1;
		TestFalse(TEXT("Wrong player rejected"), Manager->ChooseSlotValue(Players[1], ChosenReel, RequestId));
		TestFalse(TEXT("Missing player rejected"), Manager->ChooseSlotValue(nullptr, ChosenReel, RequestId));
		TestFalse(TEXT("Stale request id rejected"), Manager->ChooseSlotValue(Players[0], ChosenReel, RequestId - 1));
		TestFalse(TEXT("Unknown request id rejected"), Manager->ChooseSlotValue(Players[0], ChosenReel, RequestId + 1));
		TestFalse(TEXT("Negative reel rejected"), Manager->ChooseSlotValue(Players[0], -1, RequestId));
		TestFalse(TEXT("Reel past the last one rejected"), Manager->ChooseSlotValue(Players[0], Values.Num(), RequestId));
		Manager->CurrentPhase = ETurnPhase::ReadyForSlot;
		TestFalse(TEXT("Wrong phase rejected"), Manager->ChooseSlotValue(Players[0], ChosenReel, RequestId));
		Manager->CurrentPhase = ETurnPhase::WaitingForSlotResult;
		TestTrue(TEXT("Rejected answers leave the offer open"),
			Players[0]->HasPendingSlotChoices() && SlotMachine->IsAwaitingChoice() && Manager->bSlotChoicePending);

		// The player's own click: PlayerController wrapper -> server RPC -> ChooseSlotValue.
		Players[1]->ChooseSlotValue(ChosenReel);
		TestEqual(TEXT("A player without an offer sends nothing"), Manager->CurrentPhase, ETurnPhase::WaitingForSlotResult);
		Players[0]->ChooseSlotValue(ChosenReel);
		TestEqual(TEXT("The chosen value starts the move"), Manager->CurrentPhase, ETurnPhase::Moving);
		TestEqual(TEXT("The chosen reel's value is the step count"), Manager->PendingMovementSteps, Values[ChosenReel]);
		TestFalse(TEXT("Choosing closes the player's offer"), Players[0]->HasPendingSlotChoices());
		TestFalse(TEXT("Choosing closes the server's offer"), Manager->bSlotChoicePending);
		TestFalse(TEXT("A second answer is rejected"), Manager->ChooseSlotValue(Players[0], ChosenReel, RequestId));

		// A turn that ends while its values are offered: the offer closes and the machine is freed.
		Manager->EndTurn();
		if (!TestEqual(TEXT("Player 2's turn"), Manager->ActivePlayerIndex, 1))
		{
			return;
		}
		Players[1]->ServerRequestSkipItem();
		Players[1]->ServerRequestSpin();
		TickUntilReelsStop(SlotMachine);
		TestTrue(TEXT("Player 2 is offered values"), Players[1]->HasPendingSlotChoices());
		const int32 EliminatedRequestId = Manager->SlotChoiceRequestId;
		Manager->EliminatePlayer(1);
		TestFalse(TEXT("Eliminating the choosing player closes their offer"), Players[1]->HasPendingSlotChoices());
		TestFalse(TEXT("The slot machine no longer waits for a value"), SlotMachine->IsAwaitingChoice());
		TestEqual(TEXT("The turn passes on"), Manager->ActivePlayerIndex, 2);
		TestEqual(TEXT("The next turn starts with the item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
		TestEqual(TEXT("The thrown-away value moves nobody"), Manager->PendingMovementSteps, 0);
		TestFalse(TEXT("The old offer cannot be answered"), Manager->ChooseSlotValue(Players[1], 0, EliminatedRequestId));

		// A turn that ends while the reels still turn: nobody is offered the result.
		Players[2]->ServerRequestSkipItem();
		Players[2]->ServerRequestSpin();
		TestTrue(TEXT("Player 3's reels turn"), SlotMachine->IsSpinning());
		Manager->EliminatePlayer(2);
		TickUntilReelsStop(SlotMachine);
		TestFalse(TEXT("The eliminated spinner is not offered the result"), Players[2]->HasPendingSlotChoices());
		TestFalse(TEXT("The next player is not offered someone else's spin"), Players[3]->HasPendingSlotChoices());
		TestFalse(TEXT("The late result frees the machine"), SlotMachine->IsAwaitingChoice());
		TestEqual(TEXT("Player 4's turn is untouched"), Manager->CurrentPhase, ETurnPhase::ItemChoice);

		// The server key tester picks for the active player through the same validation.
		ATurnSystemKeyTester* Tester = World->SpawnActor<ATurnSystemKeyTester>();
		Tester->TurnManager = Manager;
		Players[3]->ServerRequestSkipItem();
		Players[3]->ServerRequestSpin();
		TestEqual(TEXT("The next player can spin again"), Manager->CurrentPhase, ETurnPhase::WaitingForSlotResult);
		TickUntilReelsStop(SlotMachine);
		TestTrue(TEXT("Player 4 is offered values"), Players[3]->HasPendingSlotChoices());
		TestFalse(TEXT("Key tester cannot pick a missing reel"), Tester->TryChooseSlotValue(SlotMachine->GetMoveOptions().Num()));
		TestTrue(TEXT("Key tester picks a value for the active player"), Tester->TryChooseSlotValue(0));
		TestEqual(TEXT("The key tester's pick starts the move"), Manager->CurrentPhase, ETurnPhase::Moving);
		TestFalse(TEXT("The key tester's pick closes the player's offer"), Players[3]->HasPendingSlotChoices());
		TestFalse(TEXT("Key tester cannot pick twice"), Tester->TryChooseSlotValue(0));
		Tester->Destroy();

		// After the move the turn ends by itself: the landing starts the countdown. This world does not tick, so the
		// test ends the turn itself, as the countdown would.
		Manager->FinishBoardMovement();
		if (!TestEqual(TEXT("Player 4's move ends in ResolvingTile"), Manager->CurrentPhase, ETurnPhase::ResolvingTile))
		{
			return;
		}
		const FTimerManager& Timers = World->GetTimerManager();
		TestTrue(TEXT("The landing starts the countdown to the end of the turn"),
			Timers.IsTimerActive(Manager->AutoEndTurnTimer) || Timers.IsTimerPending(Manager->AutoEndTurnTimer));
		Manager->OnTileResolved();
		TestEqual(TEXT("The turn passes on"), Manager->ActivePlayerIndex, 0);
		TestEqual(TEXT("The next round starts"), Manager->RoundNumber, 2);
		TestEqual(TEXT("The next turn starts with the item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
		TestFalse(TEXT("The item choice stops the countdown"), Timers.TimerExists(Manager->AutoEndTurnTimer));

		// Key 5 of the key tester calls OnTileResolved directly on the server; that also ends the turn.
		Players[0]->RequestSkipItem();
		Players[0]->RequestSpin();
		TickUntilReelsStop(SlotMachine);
		Players[0]->ChooseSlotValue(0);
		Manager->FinishBoardMovement();
		if (TestEqual(TEXT("Player 1's move ends in ResolvingTile"), Manager->CurrentPhase, ETurnPhase::ResolvingTile))
		{
			Manager->OnTileResolved();
			TestEqual(TEXT("A direct OnTileResolved (key 5) still ends the turn"), Manager->ActivePlayerIndex, 3);
		}

		// Jackpots: rig the reel strips so the spin lands on a known result.
		const FArrayProperty* StripsProperty = CastField<FArrayProperty>(
			USlotMachineMechanic::StaticClass()->FindPropertyByName(TEXT("ReelStrips")));
		if (!TestNotNull(TEXT("Reel strips can be rigged"), StripsProperty))
		{
			return;
		}
		TArray<FSlotReelStrip>& Strips = *StripsProperty->ContainerPtrToValuePtr<TArray<FSlotReelStrip>>(SlotMachine);

		// Spins for the active player and returns their controller, or null if the turn is not ready to spin.
		auto SpinForActivePlayer = [&]() -> AChaosCarnivalPlayerController*
		{
			if (Manager->CurrentPhase != ETurnPhase::ItemChoice || !Players.IsValidIndex(Manager->ActivePlayerIndex))
			{
				return nullptr;
			}
			AChaosCarnivalPlayerController* PC = Players[Manager->ActivePlayerIndex];
			PC->RequestSkipItem();
			PC->RequestSpin();
			TickUntilReelsStop(SlotMachine);
			return PC;
		};

		// Three of a kind: the player picks any move from 1 to 10.
		using enum ESlotSymbol;
		Strips = { { { Apple } }, { { Apple } }, { { Apple } }, { { Lemon } } };
		AChaosCarnivalPlayerController* ThreePC = SpinForActivePlayer();
		if (!TestNotNull(TEXT("A turn is ready for the three-of-a-kind spin"), ThreePC))
		{
			return;
		}
		TestEqual(TEXT("Three equal symbols are three of a kind"), SlotMachine->GetJackpot(), ESlotJackpot::ThreeOfAKind);
		const TArray<FSlotChoiceOption> JackpotOffer = ThreePC->GetPendingSlotChoices();
		if (TestEqual(TEXT("Three of a kind offers ten moves"), JackpotOffer.Num(), 10))
		{
			TestTrue(TEXT("Jackpot moves go from 1 to 10"), JackpotOffer[0].Value == 1 && JackpotOffer[9].Value == 10);
			TestTrue(TEXT("Jackpot moves are marked"), JackpotOffer[9].bJackpot);
		}
		TestFalse(TEXT("No eleventh jackpot move"), Manager->ChooseSlotValue(ThreePC, 10, Manager->SlotChoiceRequestId));
		ThreePC->ChooseSlotValue(9);
		TestEqual(TEXT("The picked jackpot move is the step count"), Manager->PendingMovementSteps, 10);
		TestEqual(TEXT("The jackpot move starts the move"), Manager->CurrentPhase, ETurnPhase::Moving);
		Manager->FinishBoardMovement();
		Manager->OnTileResolved();

		// Four of a kind: the player gets two Joker Cards and picks a reel as usual. Reels past the list use the last strip.
		Strips = { { { Seven } } };
		const int32 FourPlayer = Manager->ActivePlayerIndex;
		const AChaosCarnivalPlayerState* FourState = Manager->GetBoardPlayerState(FourPlayer);
		const UJokerCardComponent* FourJokers = FourState ? FourState->GetJokerCardComponent() : nullptr;
		if (!TestNotNull(TEXT("The four-of-a-kind player has Joker Cards"), FourJokers))
		{
			return;
		}
		const int32 JokersBefore = FourJokers->GetJokerCards();
		AChaosCarnivalPlayerController* FourPC = SpinForActivePlayer();
		if (!TestNotNull(TEXT("A turn is ready for the four-of-a-kind spin"), FourPC))
		{
			return;
		}
		TestEqual(TEXT("Four equal symbols are four of a kind"), SlotMachine->GetJackpot(), ESlotJackpot::FourOfAKind);
		TestEqual(TEXT("Four of a kind gives two Joker Cards"), FourJokers->GetJokerCards(), JokersBefore + 2);
		TestEqual(TEXT("Four of a kind still offers one value per reel"),
			FourPC->GetPendingSlotChoices().Num(), SlotMachine->GetRolledSymbols().Num());

		// Give the isolated world a local player and a map camera for the pending choice.
		auto* GameState = World->SpawnActor<AChaosCarnivalGameState>();
		World->SetGameState(GameState);
		GameState->SetTurnState(ETurnPhase::WaitingForSlotResult, FourPlayer, Manager->RoundNumber, 10);
		World->SpawnActor<AActor>()->Tags.Add(TEXT("MapCamera"));
		auto* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
		LocalPlayer->PlayerController = FourPC;
		FourPC->Player = LocalPlayer;
		World->AddController(FourPC);
		auto* Panel = CreateWidget<USlotChoicePanelWidget>(FourPC,
			GetDefault<UChaosCarnivalSettings>()->SlotChoicePanelClass.LoadSynchronous());
		if (TestNotNull(TEXT("Slot choice panel"), Panel))
		{
			const auto Widget = Panel->TakeWidget();
			TestTrue(TEXT("Slot choices start visible"), Panel->IsVisible());
			FourPC->ToggleMapView();
			TestTrue(TEXT("Map hides the choices"), FourPC->IsShowingMap() && !Panel->IsVisible());
			FourPC->ToggleMapView();
			TestTrue(TEXT("Closing the map restores the choices"), !FourPC->IsShowingMap() && Panel->IsVisible());
		}
		FourPC->Player = nullptr;
		LocalPlayer->PlayerController = nullptr;
		FourPC->ChooseSlotValue(0);
		TestEqual(TEXT("Four Sevens move seven tiles"), Manager->PendingMovementSteps, 7);
	};

	RunScenario();
	World->DestroyWorld(false);
	return true;
}

#endif
