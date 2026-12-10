#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "Tiles/TileManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopTileTest,
	"ChaosCarnival.Shop.TileOpensShop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Landing on a tagged shop tile asks the player's machine to open the shop. The turn ends by itself
 * AutoEndTurnDelay seconds after the landing, but an open shop holds it until the shop closes.
 * This world has no local players, so no widget is made and the shop reports that it could not open.
 */
bool FShopTileTest::RunTest(const FString& Parameters)
{
	UClass* TileClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/ChaosCarnavial/Blueprints/BP_Tile.BP_Tile_C"));
	if (!TestNotNull(TEXT("Existing BP_Tile class"), TileClass)) return false;
	FArrayProperty* LinksProperty = FindFProperty<FArrayProperty>(TileClass, TEXT("AdjacentSpaces"));
	FObjectPropertyBase* LinkProperty = LinksProperty ? CastField<FObjectPropertyBase>(LinksProperty->Inner) : nullptr;
	if (!TestNotNull(TEXT("BP_Tile actor link array"), LinkProperty)) return false;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// A straight line of tiles: 0 -> 1 -> 2. Tile 1 is a shop tile.
	AActor* Tiles[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Tiles[Index] = World->SpawnActor<AActor>(TileClass, FVector(Index * 300.f, 0, 0), FRotator::ZeroRotator, Spawn);
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScriptArrayHelper Links(LinksProperty, LinksProperty->ContainerPtrToValuePtr<void>(Tiles[Index]));
		Links.EmptyAndAddValues(Index < 2 ? 1 : 0);
		if (Index < 2)
		{
			LinkProperty->SetObjectPropertyValue(Links.GetRawPtr(0), Tiles[Index + 1]);
		}
	}

	ATurnManager* Manager = World->SpawnActor<ATurnManager>();
	auto* TileManager = World->SpawnActor<ATileManager>();
	Tiles[1]->Tags.Add(TileManager->ShopTileTag);
	auto AdvanceTile = [&]()
	{
		Manager->StartNextTile();
		if (Manager->MovementDestination) Manager->CompleteTileStep();
	};
	Manager->StartTile = Tiles[0];
	Manager->PlayerCount = 2;
	Manager->DispatchBeginPlay();

	TArray<AChaosCarnivalPlayerController*> Players;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
		PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
		PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
		Manager->RegisterPlayer(PC);
		Players.Add(PC);
	}
	TestEqual(TEXT("Two players start the turn"), Manager->CurrentPhase, ETurnPhase::ItemChoice);

	UTicketComponent* Tickets = Players[0]->GetPlayerState<AChaosCarnivalPlayerState>()->GetTicketComponent();
	if (!TestNotNull(TEXT("Player 1 has tickets"), Tickets)) return false;
	const int32 TicketsBefore = Tickets->GetTickets();

	// Player 1 lands on the shop tile.
	Manager->SkipItem(0);
	Manager->ActivateSlot(0);
	Manager->OnSlotResult(1);
	AdvanceTile();
	TestEqual(TEXT("Player 1 is on the shop tile"),
		Players[0]->GetPlayerState<AChaosCarnivalPlayerState>()->CurrentTile.Get(), Tiles[1]);
	TestEqual(TEXT("The shop tile resolves in ResolvingTile"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	TestEqual(TEXT("A shop tile gives and takes no tickets"), Tickets->GetTickets(), TicketsBefore);
	TestEqual(TEXT("Player 1 is still the active player"), Manager->ActivePlayerIndex, 0);

	// The world does not tick, so tick its timers. The frame counter must move on before each Tick, as in BoardMonsterTest.
	const FTimerManager& Timers = World->GetTimerManager();
	auto AdvanceTime = [World](float Seconds)
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(0.f);
		++GFrameCounter;
		World->GetTimerManager().Tick(Seconds);
	};
	auto IsPlayerOneResolving = [&]()
	{
		return Manager->CurrentPhase == ETurnPhase::ResolvingTile && Manager->ActivePlayerIndex == 0;
	};
	const float Delay = Manager->AutoEndTurnDelay;
	TestTrue(TEXT("The turn ends by itself after the landing"), Delay > 0.f);

	TestFalse(TEXT("A shop that could not open does not hold the turn"), Manager->ShopWaitingFor.IsValid());
	TestTrue(TEXT("So the countdown to the end of the turn runs"), Timers.TimerExists(Manager->AutoEndTurnTimer));

	// Hold the turn as an open shop does.
	Manager->WaitForShop(Players[1]);
	TestFalse(TEXT("Another player's shop does not hold the turn"), Manager->ShopWaitingFor.IsValid());
	Manager->WaitForShop(Players[0]);
	TestTrue(TEXT("The active player's shop holds the turn"), Manager->ShopWaitingFor.Get() == Players[0]);
	AdvanceTime(Delay + 5.f);
	TestTrue(TEXT("The turn does not end while the shop is open"), IsPlayerOneResolving());

	Manager->ShopClosed(Players[1]);
	TestTrue(TEXT("Another player's shop closing changes nothing"),
		Manager->ShopWaitingFor.Get() == Players[0] && !Timers.TimerExists(Manager->AutoEndTurnTimer));

	Manager->ShopClosed(Players[0]);
	TestFalse(TEXT("Closing the shop lets go of the turn"), Manager->ShopWaitingFor.IsValid());
	AdvanceTime(Delay * 0.5f);
	TestTrue(TEXT("The turn is still running halfway through the countdown"), IsPlayerOneResolving());
	AdvanceTime(Delay * 0.5f + 0.1f);
	TestEqual(TEXT("The turn passes to player 2 after the countdown"), Manager->ActivePlayerIndex, 1);
	TestEqual(TEXT("The next player gets item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);

	// Add a second tile type to the shop and exercise its effects through a real landing.
	if (TestTrue(TEXT("The board uses the placed TileManager"), Manager->TileManager == TileManager))
	{
		auto& BonusType = TileManager->TileTypes.AddDefaulted_GetRef();
		BonusType.TileTag = TEXT("BonusTile");
		Tiles[1]->Tags.Add(BonusType.TileTag);
		for (int32 Amount : {MIN_int32, 7})
		{
			auto* Effect = NewObject<UBoardTicketEffect>(TileManager);
			Effect->Amount = Amount;
			BonusType.Effects.Add(Effect);
		}
		Manager->SkipItem(1);
		Manager->ActivateSlot(1);
		Manager->OnSlotResult(1);
		AdvanceTile();
		auto* SecondPlayer = Players[1]->GetPlayerState<AChaosCarnivalPlayerState>();
		TestEqual(TEXT("Both effects run in order: empty balance, then give seven"), SecondPlayer->GetTicketComponent()->GetTickets(), 7);
		TestEqual(TEXT("The second landing resolves in ResolvingTile"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	}

	Manager->Destroy();
	World->DestroyWorld(false);
	return true;
}

#endif
