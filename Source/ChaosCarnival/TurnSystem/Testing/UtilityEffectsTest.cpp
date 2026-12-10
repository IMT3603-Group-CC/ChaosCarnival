#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Items/UtilityItemDefinition.h"
#include "Items/WeaponItemDefinition.h"
#include "Items/TrapItemDefinition.h"
#include "Shop/ChaosShopCatalog.h"
#include "TurnSystem/SlotChoiceTypes.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUtilityEffectsTest,
	"ChaosCarnival.Items.UtilityEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Rocket Skates add steps to this turn's move, Bubble of Trouble blocks the next weapon or trap hit,
 * and Rigged Reel lets the player spin the slot machine again instead of taking the values they rolled.
 */
bool FUtilityEffectsTest::RunTest(const FString& Parameters)
{
	const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
	UWeaponItemDefinition* Confetti = Cast<UWeaponItemDefinition>(Items[0]);
	UTrapItemDefinition* Mine = Cast<UTrapItemDefinition>(Items[3]);
	UUtilityItemDefinition* Skates = Cast<UUtilityItemDefinition>(Items[5]);
	UUtilityItemDefinition* Bubble = Cast<UUtilityItemDefinition>(Items[6]);
	UUtilityItemDefinition* Reel = Cast<UUtilityItemDefinition>(Items[7]);
	if (!TestTrue(TEXT("Catalog items"), Confetti && Mine && Skates && Bubble && Reel
		&& Skates->Effect == EUtilityEffect::ExtraSteps && Bubble->Effect == EUtilityEffect::Shield
		&& Reel->Effect == EUtilityEffect::Reroll))
	{
		return false;
	}

	// The slot machine Blueprint's script needs this, as the test world has no GameMode.
	FEditorScriptExecutionGuard ScriptGuard;
	FItemTestBoard Board;
	if (!Board.Build(*this, 30, 3, {Confetti, Mine, Skates, Bubble, Reel}, true))
	{
		Board.Destroy();
		return false;
	}
	ATurnManager* Manager = Board.Manager;

	// Player 1: Rocket Skates add their steps to the roll.
	TestTrue(TEXT("Rocket Skates are used"), Manager->UseInventoryItem(0, Skates, nullptr));
	Board.Move(0, 2);
	TestEqual(TEXT("Rocket Skates add their steps"), Board.States[0]->CurrentTile.Get(), Board.Tiles[2 + Skates->Magnitude]);
	Manager->OnTileResolved();

	// Player 2: Bubble of Trouble gives a shield.
	TestTrue(TEXT("Bubble of Trouble is used"), Manager->UseInventoryItem(1, Bubble, nullptr));
	TestEqual(TEXT("Player 2 has a shield"), Manager->GetShields(1), Bubble->Magnitude);
	Board.FinishTurn(1);

	// Player 3: the shield blocks the Confetti Cannon.
	UHealthComponent* Health = Board.States[1]->GetHealthComponent();
	const int32 HealthBefore = Health->GetHealth();
	TestTrue(TEXT("Confetti Cannon is used"), Manager->UseInventoryItem(2, Confetti, Board.States[1]));
	TestEqual(TEXT("The shield blocks the hit"), Health->GetHealth(), HealthBefore);
	TestEqual(TEXT("The shield is used up"), Manager->GetShields(1), 0);
	Manager->ApplyWeaponEffect(2, *Confetti, Board.States[1]);
	TestEqual(TEXT("Without a shield the next hit lands"), Health->GetHealth(), HealthBefore - Confetti->Magnitude);

	// A shield also blocks a trap, which is still used up.
	Manager->Shields.Add(0, 1);
	Manager->PlaceTrap(1, *Mine, Board.Tiles[20]);
	UHealthComponent* Player1Health = Board.States[0]->GetHealthComponent();
	const int32 Player1Before = Player1Health->GetHealth();
	Manager->TriggerTrap(0, Board.Tiles[20]);
	TestEqual(TEXT("The shield blocks the trap"), Player1Health->GetHealth(), Player1Before);
	TestFalse(TEXT("The blocked trap is used up"), Manager->HasTrap(Board.Tiles[20]));
	TestEqual(TEXT("The shield is used up by the trap"), Manager->GetShields(0), 0);
	Board.FinishTurn(2);

	// Round 2, player 1: Rigged Reel adds "Spin again" to the values.
	TestEqual(TEXT("Round 2 starts with player 1"), Manager->ActivePlayerIndex, 0);
	TestTrue(TEXT("Rigged Reel is used"), Manager->UseInventoryItem(0, Reel, nullptr));
	Board.Players[0]->RequestSpin();
	Board.TickUntilReelsStop();
	const TArray<FSlotChoiceOption> First = Board.Players[0]->GetPendingSlotChoices();
	const int32 Values = Manager->SlotMachine->GetMoveOptions().Num();
	if (TestEqual(TEXT("The values plus Spin again are offered"), First.Num(), Values + 1))
	{
		TestTrue(TEXT("Spin again comes last"), First.Last().bSpinAgain
			&& First.Last().ReelIndex == FSlotChoiceOptions::SpinAgainIndex);
	}

	// Each extra spin throws the values away and spins again, until the Rigged Reel's spins are used up.
	auto OffersSpinAgain = [](const TArray<FSlotChoiceOption>& Options)
	{
		return Options.ContainsByPredicate([](const FSlotChoiceOption& Option) { return Option.bSpinAgain; });
	};
	TArray<FSlotChoiceOption> Latest = First;
	for (int32 Spin = 0; Spin < Reel->Magnitude; ++Spin)
	{
		TestTrue(TEXT("Spin again is offered while extra spins are left"), OffersSpinAgain(Latest));
		Board.Players[0]->ChooseSlotValue(FSlotChoiceOptions::SpinAgainIndex);
		TestEqual(TEXT("Spinning again waits for the new result"), Manager->CurrentPhase, ETurnPhase::WaitingForSlotResult);
		TestTrue(TEXT("The reels spin again"), Manager->SlotMachine->IsSpinning());
		Board.TickUntilReelsStop();
		Latest = Board.Players[0]->GetPendingSlotChoices();
	}
	TestEqual(TEXT("Only the new values are offered after the extra spins"), Latest.Num(), Manager->SlotMachine->GetMoveOptions().Num());
	TestFalse(TEXT("Spin again is gone once used"), OffersSpinAgain(Latest));
	TestFalse(TEXT("A used extra spin can't be taken again"),
		Manager->ChooseSlotValue(Board.Players[0], FSlotChoiceOptions::SpinAgainIndex, Manager->SlotChoiceRequestId));

	Board.Players[0]->ChooseSlotValue(0);
	TestNotEqual(TEXT("Picking a new value moves the player"), Manager->CurrentPhase, ETurnPhase::WaitingForSlotResult);

	Board.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHealEffectTest,
	"ChaosCarnival.Items.HealEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Chaos Juice gives the user health back, up to their maximum. At full health it would be wasted, so it can't be used then.
 */
bool FHealEffectTest::RunTest(const FString& Parameters)
{
	UUtilityItemDefinition* Juice = Cast<UUtilityItemDefinition>(UChaosShopCatalog::GetChaosItems().Last());
	if (!TestTrue(TEXT("Chaos Juice is in the catalog"), Juice && Juice->Effect == EUtilityEffect::Heal))
	{
		return false;
	}

	FItemTestBoard Board;
	if (!Board.Build(*this, 10, 2, {Juice}))
	{
		Board.Destroy();
		return false;
	}
	ATurnManager* Manager = Board.Manager;
	FString LastMessage;
	Manager->OnSabotageReported.AddLambda([&LastMessage](AChaosCarnivalPlayerState*, AChaosCarnivalPlayerState*, const FText& Message)
	{
		LastMessage = Message.ToString();
	});

	// Player 1 has full health, so the juice stays in their inventory.
	UHealthComponent* Health = Board.States[0]->GetHealthComponent();
	TestFalse(TEXT("Chaos Juice can't be used at full health"), Manager->UseInventoryItem(0, Juice, nullptr));
	TestEqual(TEXT("The player keeps it"), Board.Players[0]->Inventory->GetItemCount(Juice), 1);
	TestEqual(TEXT("They can still pick an item"), Board.Phase(), ETurnPhase::ItemChoice);

	// Once hurt, it gives its health back.
	FDamageInfo Hit;
	Hit.Amount = Juice->Magnitude + 15;
	Health->ApplyDamage(Hit);
	TestTrue(TEXT("Chaos Juice is used once the player is hurt"), Manager->UseInventoryItem(0, Juice, nullptr));
	TestEqual(TEXT("It gives its health back"), Health->GetHealth(), Health->GetMaxHealth() - 15);
	TestEqual(TEXT("It is used up"), Board.Players[0]->Inventory->GetItemCount(Juice), 0);
	TestTrue(TEXT("Everyone is told how much health came back"), LastMessage.Contains(TEXT("Chaos Juice"))
		&& LastMessage.Contains(FString::Printf(TEXT("+%d health"), Juice->Magnitude)));
	TestEqual(TEXT("Then the turn moves on to the slot machine"), Board.Phase(), ETurnPhase::ReadyForSlot);
	Board.FinishTurn(0);

	// Player 2 is only a little hurt: it heals them up to their maximum, no further.
	UHealthComponent* Player2Health = Board.States[1]->GetHealthComponent();
	Hit.Amount = 10;
	Player2Health->ApplyDamage(Hit);
	TestTrue(TEXT("Chaos Juice is used when a little hurt"), Manager->UseInventoryItem(1, Juice, nullptr));
	TestEqual(TEXT("It heals no further than the maximum"), Player2Health->GetHealth(), Player2Health->GetMaxHealth());
	TestTrue(TEXT("The message counts only the health that came back"), LastMessage.Contains(TEXT("+10 health")));

	Board.Destroy();
	return true;
}

#endif
