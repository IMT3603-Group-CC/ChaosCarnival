#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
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
	/** The item test board, plus the three catalog weapons every player holds. */
	struct FBoard : FItemTestBoard
	{
		UWeaponItemDefinition* Confetti = nullptr;
		UWeaponItemDefinition* SpringBox = nullptr;
		UWeaponItemDefinition* Tornado = nullptr;

		bool Build(FAutomationTestBase& Test, int32 TileCount, int32 PlayerCount)
		{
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
			return FItemTestBoard::Build(Test, TileCount, PlayerCount, {Confetti, SpringBox, Tornado});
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

	// The pushed pawn faces backwards, so the next fork needs the tile that leads to the new one to know the way in.
	const int32 PushedTo = 5 - Board.SpringBox->Magnitude;
	TestEqual(TEXT("After a push the previous tile is the one leading to the new tile"), Board.States[0]->PreviousTile.Get(),
		PushedTo > 0 ? Board.Tiles[PushedTo - 1] : nullptr);

	// A push near the start stops at the start tile.
	Manager->PushPlayerBack(0, 10);
	TestEqual(TEXT("A push back stops at the start tile"), Board.States[0]->CurrentTile.Get(), Board.Tiles[0]);
	TestNull(TEXT("Nothing leads to the start tile, so there is no previous tile"), Board.States[0]->PreviousTile.Get());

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
