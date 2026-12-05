#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Items/TrapItemDefinition.h"
#include "Shop/ChaosShopCatalog.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrapEffectsTest,
	"ChaosCarnival.Items.TrapEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * A trap waits on the tile it was dropped on until a rival lands there. Popcorn Mine deals damage and Glue Geyser
 * makes the victim skip their next turns. A player's own trap doesn't hit them.
 */
bool FTrapEffectsTest::RunTest(const FString& Parameters)
{
	const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
	UTrapItemDefinition* Mine = Cast<UTrapItemDefinition>(Items[3]);
	UTrapItemDefinition* Glue = Cast<UTrapItemDefinition>(Items[4]);
	if (!TestTrue(TEXT("Catalog traps"), Mine && Glue && Mine->Effect == ETrapEffect::Damage && Glue->Effect == ETrapEffect::SkipTurn))
	{
		return false;
	}

	FItemTestBoard Board;
	if (!Board.Build(*this, 8, 3, {Mine, Glue}))
	{
		Board.Destroy();
		return false;
	}
	ATurnManager* Manager = Board.Manager;
	AActor* const* Tiles = Board.Tiles.GetData();

	// Round 1, player 1: drop the Popcorn Mine on tile 2.
	Board.States[0]->CurrentTile = Tiles[2];
	TestTrue(TEXT("Popcorn Mine is dropped"), Manager->UseInventoryItem(0, Mine, nullptr));
	TestTrue(TEXT("The mine waits on the user's tile"), Manager->HasTrap(Tiles[2]));
	TestEqual(TEXT("Dropping a trap moves on to the slot machine"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);
	Board.FinishTurn(0);

	// Player 2: a tile only holds one trap. Drop the Glue Geyser on tile 4 instead.
	Board.States[1]->CurrentTile = Tiles[2];
	TestFalse(TEXT("A tile only holds one trap"), Manager->UseInventoryItem(1, Glue, nullptr));
	TestEqual(TEXT("The refused trap is kept"), Board.Players[1]->Inventory->GetItemCount(Glue), 1);
	Board.States[1]->CurrentTile = Tiles[4];
	TestTrue(TEXT("Glue Geyser is dropped"), Manager->UseInventoryItem(1, Glue, nullptr));
	Board.FinishTurn(1);

	// Player 3 lands on the mine.
	UHealthComponent* Health = Board.States[2]->GetHealthComponent();
	const int32 HealthBefore = Health->GetHealth();
	Board.States[2]->CurrentTile = Tiles[1];
	Manager->SkipItem(2);
	Board.Move(2, 1);
	TestEqual(TEXT("Player 3 lands on the mine"), Board.States[2]->CurrentTile.Get(), Tiles[2]);
	TestEqual(TEXT("The mine deals its damage"), Health->GetHealth(), HealthBefore - Mine->Magnitude);
	TestEqual(TEXT("The hit is a trap hit"), Health->GetLastDamageInfo().SourceType, EDamageSourceType::Trap);
	TestTrue(TEXT("The hit is credited to the trap's owner"), Health->GetLastDamageInfo().InstigatorPlayer == Board.States[0]);
	TestFalse(TEXT("The mine is used up"), Manager->HasTrap(Tiles[2]));
	TestEqual(TEXT("The turn goes on as normal"), Manager->CurrentPhase, ETurnPhase::ResolvingTile);
	Manager->OnTileResolved();

	// Round 2, player 1 lands on the Glue Geyser.
	TestEqual(TEXT("Round 2 starts with player 1"), Manager->ActivePlayerIndex, 0);
	Board.States[0]->CurrentTile = Tiles[3];
	Manager->SkipItem(0);
	Board.Move(0, 1);
	TestFalse(TEXT("The Glue Geyser is used up"), Manager->HasTrap(Tiles[4]));
	TestEqual(TEXT("Player 1 will skip the Glue Geyser's turns"), Manager->GetSkippedTurns(0), Glue->Magnitude);
	Manager->OnTileResolved();

	// Player 2 drops a mine and later lands on it themselves.
	Board.States[1]->CurrentTile = Tiles[6];
	TestTrue(TEXT("Player 2 drops a mine"), Manager->UseInventoryItem(1, Mine, nullptr));
	Board.FinishTurn(1);
	Board.FinishTurn(2);

	// Round 3: player 1 is skipped.
	TestEqual(TEXT("The skipped player's turn is passed over"), Manager->ActivePlayerIndex, 1);
	TestEqual(TEXT("One skip is used up"), Manager->GetSkippedTurns(0), Glue->Magnitude - 1);
	UHealthComponent* OwnerHealth = Board.States[1]->GetHealthComponent();
	const int32 OwnerHealthBefore = OwnerHealth->GetHealth();
	Board.States[1]->CurrentTile = Tiles[5];
	Manager->SkipItem(1);
	Board.Move(1, 1);
	TestEqual(TEXT("Player 2 lands on their own mine"), Board.States[1]->CurrentTile.Get(), Tiles[6]);
	TestEqual(TEXT("A player's own trap doesn't hit them"), OwnerHealth->GetHealth(), OwnerHealthBefore);
	TestTrue(TEXT("Their own trap stays"), Manager->HasTrap(Tiles[6]));
	Manager->OnTileResolved();
	Board.FinishTurn(2);

	// The Glue Geyser's other skips pass player 1 over in the next rounds too.
	for (int32 Skip = 1; Skip < Glue->Magnitude; ++Skip)
	{
		TestEqual(TEXT("Player 1 is passed over again"), Manager->ActivePlayerIndex, 1);
		Board.FinishTurn(1);
		Board.FinishTurn(2);
	}
	TestEqual(TEXT("All the skips are used up"), Manager->GetSkippedTurns(0), 0);

	// Then player 1 plays again.
	TestEqual(TEXT("After the skipped turns, player 1 plays again"), Manager->ActivePlayerIndex, 0);

	Board.Destroy();
	return true;
}

#endif
