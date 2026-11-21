#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/WeaponItemDefinition.h"
#include "Shop/ChaosShopCatalog.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"
#include "UObject/Script.h"

namespace WeaponEffectsTest
{
	/** A board of TileCount tiles in a straight line, a TurnManager and PlayerCount players with the three weapons. */
	struct FBoard
	{
		UWorld* World = nullptr;
		ATurnManager* Manager = nullptr;
		TArray<AActor*> Tiles;
		TArray<AChaosCarnivalPlayerController*> Players;
		TArray<AChaosCarnivalPlayerState*> States;
		UWeaponItemDefinition* Confetti = nullptr;
		UWeaponItemDefinition* SpringBox = nullptr;
		UWeaponItemDefinition* Tornado = nullptr;

		bool Build(FAutomationTestBase& Test, int32 TileCount, int32 PlayerCount)
		{
			UClass* TileClass = LoadClass<AActor>(nullptr, TEXT("/Game/ChaosCarnavial/Blueprints/BP_Tile.BP_Tile_C"));
			FArrayProperty* LinksProperty = TileClass ? FindFProperty<FArrayProperty>(TileClass, TEXT("AdjacentSpaces")) : nullptr;
			FObjectPropertyBase* LinkProperty = LinksProperty ? CastField<FObjectPropertyBase>(LinksProperty->Inner) : nullptr;
			if (!Test.TestNotNull(TEXT("BP_Tile actor link array"), LinkProperty)) return false;

			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (!Test.TestNotNull(TEXT("Isolated test world"), World)) return false;
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

			for (int32 Index = 0; Index < TileCount; ++Index)
			{
				Tiles.Add(World->SpawnActor<AActor>(TileClass, FVector(Index * 300.f, 0, 0), FRotator::ZeroRotator, Spawn));
			}
			for (int32 Index = 0; Index < TileCount; ++Index)
			{
				FScriptArrayHelper Links(LinksProperty, LinksProperty->ContainerPtrToValuePtr<void>(Tiles[Index]));
				const bool bHasNext = Index + 1 < TileCount;
				Links.EmptyAndAddValues(bHasNext ? 1 : 0);
				if (bHasNext)
				{
					LinkProperty->SetObjectPropertyValue(Links.GetRawPtr(0), Tiles[Index + 1]);
				}
			}

			Manager = World->SpawnActor<ATurnManager>();
			Manager->StartTile = Tiles[0];
			Manager->PlayerCount = PlayerCount;
			Manager->DispatchBeginPlay();

			const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
			Confetti = Cast<UWeaponItemDefinition>(Items[0]);
			SpringBox = Cast<UWeaponItemDefinition>(Items[1]);
			Tornado = Cast<UWeaponItemDefinition>(Items[2]);
			if (!Test.TestTrue(TEXT("Catalog weapons"), Confetti && SpringBox && Tornado
				&& Confetti->Effect == EWeaponEffect::Damage && SpringBox->Effect == EWeaponEffect::PushBack
				&& Tornado->Effect == EWeaponEffect::StealTickets))
			{
				return false;
			}

			for (int32 Index = 0; Index < PlayerCount; ++Index)
			{
				auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
				PC->PlayerState = World->SpawnActor<AChaosCarnivalPlayerState>();
				PC->Possess(World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
				Manager->RegisterPlayer(PC);
				PC->Inventory->AddItem(Confetti, 1);
				PC->Inventory->AddItem(SpringBox, 1);
				PC->Inventory->AddItem(Tornado, 1);
				Players.Add(PC);
				States.Add(PC->GetPlayerState<AChaosCarnivalPlayerState>());

				// This world never initializes its actors, so give health its starting value like a real match does.
				UActorComponent* Health = States.Last()->GetHealthComponent();
				if (Health && !Health->HasBeenInitialized())
				{
					Health->InitializeComponent();
				}
			}
			return Test.TestEqual(TEXT("Player 1 starts with item choice"), Manager->CurrentPhase, ETurnPhase::ItemChoice);
		}

		/** Spins 1 and ends the turn, so the next player gets item choice. */
		void FinishTurn(int32 PlayerIndex)
		{
			Manager->ActivateSlot(PlayerIndex);
			Manager->OnSlotResult(1);
			Manager->StartNextTile();
			if (Manager->MovementDestination) Manager->CompleteTileStep();
			Manager->OnTileResolved();
		}

		void Destroy()
		{
			if (Manager) Manager->Destroy();
			if (World) World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponEffectsTest,
	"ChaosCarnival.Items.WeaponEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Each weapon does what it says to the rival it is used on: damage, stolen tickets or a push back along the board. */
bool FWeaponEffectsTest::RunTest(const FString& Parameters)
{
	WeaponEffectsTest::FBoard Board;
	if (!Board.Build(*this, 6, 3))
	{
		Board.Destroy();
		return false;
	}
	ATurnManager* Manager = Board.Manager;

	// Player 1 hits player 2 with the Confetti Cannon.
	UHealthComponent* Health = Board.States[1]->GetHealthComponent();
	if (!TestNotNull(TEXT("Player 2 has health"), Health)) { Board.Destroy(); return false; }
	const int32 HealthBefore = Health->GetHealth();
	TestTrue(TEXT("Player 2 has more health than the hit"), HealthBefore > Board.Confetti->Magnitude);
	TestTrue(TEXT("Confetti Cannon is used"), Manager->UseInventoryItem(0, Board.Confetti, Board.States[1]));
	TestEqual(TEXT("Confetti Cannon deals its damage"), Health->GetHealth(), HealthBefore - Board.Confetti->Magnitude);
	TestEqual(TEXT("The hit is a weapon hit"), Health->GetLastDamageInfo().SourceType, EDamageSourceType::Weapon);
	TestTrue(TEXT("The hit is credited to player 1"), Health->GetLastDamageInfo().InstigatorPlayer == Board.States[0]);
	TestEqual(TEXT("The turn moves on to the slot machine"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);
	Board.FinishTurn(0);

	// Player 2 steals from player 3, who has fewer tickets than the Ticket Tornado takes.
	UTicketComponent* Thief = Board.States[1]->GetTicketComponent();
	UTicketComponent* Victim = Board.States[2]->GetTicketComponent();
	const int32 VictimTickets = Board.Tornado->Magnitude - 2;
	Victim->AddTickets(VictimTickets);
	const int32 ThiefBefore = Thief->GetTickets();
	TestTrue(TEXT("Ticket Tornado is used"), Manager->UseInventoryItem(1, Board.Tornado, Board.States[2]));
	TestEqual(TEXT("The victim loses all they had"), Victim->GetTickets(), 0);
	TestEqual(TEXT("The thief gets what was taken"), Thief->GetTickets(), ThiefBefore + VictimTickets);
	Board.FinishTurn(1);

	// Player 3 pushes player 1 back from the last tile.
	Board.States[0]->CurrentTile = Board.Tiles[5];
	TestTrue(TEXT("Spring-Loaded Surprise is used"), Manager->UseInventoryItem(2, Board.SpringBox, Board.States[0]));
	AActor* Expected = Board.Tiles[5 - Board.SpringBox->Magnitude];
	TestEqual(TEXT("The victim is pushed back along the path"), Board.States[0]->CurrentTile.Get(), Expected);
	const FVector PawnLocation = Board.Players[0]->GetPawn()->GetActorLocation();
	TestTrue(TEXT("The victim's pawn stands on the new tile"),
		FVector::Dist2D(PawnLocation, Expected->GetActorLocation()) < 100.f);

	// A push near the start stops at the start tile.
	Manager->PushPlayerBack(0, 10);
	TestEqual(TEXT("A push back stops at the start tile"), Board.States[0]->CurrentTile.Get(), Board.Tiles[0]);

	Board.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponKnockoutTest,
	"ChaosCarnival.Items.WeaponKnockout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Knocking out the last rival ends the match, and the turn doesn't go on to the slot machine. */
bool FWeaponKnockoutTest::RunTest(const FString& Parameters)
{
	WeaponEffectsTest::FBoard Board;
	if (!Board.Build(*this, 3, 2))
	{
		Board.Destroy();
		return false;
	}

	// Leave player 2 with less health than the Confetti Cannon deals.
	UHealthComponent* Health = Board.States[1]->GetHealthComponent();
	FDamageInfo Setup;
	Setup.Amount = Health->GetHealth() - 1;
	Health->ApplyDamage(Setup);
	if (!TestEqual(TEXT("Player 2 is down to 1 health"), Health->GetHealth(), 1)) { Board.Destroy(); return false; }

	{
		// OnDied calls HandlePlayerDied through script, which this isolated world blocks without the guard.
		FEditorScriptExecutionGuard ScriptGuard;
		TestTrue(TEXT("Confetti Cannon is used"), Board.Manager->UseInventoryItem(0, Board.Confetti, Board.States[1]));
	}
	TestTrue(TEXT("Player 2 is knocked out"), Health->IsDead());
	TestTrue(TEXT("Player 2 is out of the match"), Board.Manager->IsPlayerEliminated(1));
	TestEqual(TEXT("The match is over, not waiting for a spin"), Board.Manager->CurrentPhase, ETurnPhase::GameOver);

	Board.Destroy();
	return true;
}

#endif
