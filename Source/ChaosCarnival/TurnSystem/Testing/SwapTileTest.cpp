#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Tiles/TileManager.h"
#include "UI/SwapPlayerWidget.h"
#include "Components/TextBlock.h"
#include "UObject/Script.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwapTileTest, "ChaosCarnival.Board.SwapTile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSwapTileTest::RunTest(const FString& Parameters)
{
	FItemTestBoard Board;
	if (!Board.Build(*this, 4, 3, {}))
	{
		Board.Destroy();
		return false;
	}
	auto* Turns = Board.Manager;
	auto* Active = Board.States[0];
	auto* Rival = Board.States[2];
	Rival->CurrentTile = Board.Tiles[3];
	Rival->PreviousTile = Board.Tiles[2];
	TActorIterator<ATileManager> Tiles(Board.World);
	Tiles->JokerTiles = {Board.Tiles[3]};
	Tiles->DispatchBeginPlay();
	Board.Tiles[1]->Tags.Add(Tiles->SwapTileTag);
	Turns->SkipItem(0);
	Board.Move(0, 1);
	const int32 Round = Turns->GetRoundNumber();
	TestEqual(TEXT("Landing waits for a target"), Board.Phase(), ETurnPhase::ChoosingSwapPlayer);
	TestFalse(TEXT("Another player cannot choose"), Turns->ChooseSwapPlayer(Board.Players[1], 2, Round));
	TestFalse(TEXT("Cannot choose self"), Turns->ChooseSwapPlayer(Board.Players[0], 0, Round));
	TestFalse(TEXT("Unknown seat is ignored"), Turns->ChooseSwapPlayer(Board.Players[0], 8, Round));
	TestFalse(TEXT("A stale choice is ignored"), Turns->ChooseSwapPlayer(Board.Players[0], 2, Round - 1));
	const int32 Cards = Active->GetJokerCardComponent()->GetJokerCards();
	auto* Prompt = CreateWidget<USwapPlayerWidget>(Board.World);
	const TArray<FText> Names = {FText::GetEmpty(), FText::GetEmpty(), FText::FromString(TEXT("Robin"))};
	auto* Button = Prompt ? Prompt->SetChoices(*Board.Players[0], Names, Round) : nullptr;
	if (!TestNotNull(TEXT("First eligible rival has a button"), Button))
	{
		Board.Destroy();
		return false;
	}
	auto* Label = Cast<UTextBlock>(Button->GetContent());
	TestTrue(TEXT("The button shows the rival's name"), Label && Label->GetText().EqualTo(Names[2]));
	{
		// The isolated board never initializes actors, so allow the controller RPC during the click.
		FEditorScriptExecutionGuard ScriptGuard;
		Button->OnClicked.Broadcast();
	}
	TestEqual(TEXT("The button chooses board seat 2 despite empty seats"), Board.Phase(), ETurnPhase::ResolvingTile);
	TestEqual(TEXT("Active takes rival tile"), Active->CurrentTile.Get(), Board.Tiles[3]);
	TestEqual(TEXT("Rival takes swap tile"), Rival->CurrentTile.Get(), Board.Tiles[1]);
	TestEqual(TEXT("Unchosen player stays in place"), Board.States[1]->CurrentTile.Get(), Board.Tiles[0]);
	TestEqual(TEXT("Active takes rival heading"), Active->PreviousTile.Get(), Board.Tiles[2]);
	TestEqual(TEXT("Rival takes incoming heading"), Rival->PreviousTile.Get(), Board.Tiles[0]);
	TestEqual(TEXT("Moving to a Joker tile does not award cards"), Active->GetJokerCardComponent()->GetJokerCards(), Cards);
	TestEqual(TEXT("Active pawn moves"), Board.Players[0]->GetPawn()->GetActorLocation().X, Board.Tiles[3]->GetActorLocation().X);
	TestEqual(TEXT("Rival pawn moves"), Board.Players[2]->GetPawn()->GetActorLocation().X, Board.Tiles[1]->GetActorLocation().X);
	TestFalse(TEXT("Choice applies only once"), Turns->ChooseSwapPlayer(Board.Players[0], 2, Round));
	Turns->OnTileResolved();
	Turns->SkipItem(1);
	Board.Move(1, 1);
	TestEqual(TEXT("Second player can choose"), Board.Phase(), ETurnPhase::ChoosingSwapPlayer);
	Turns->EliminatePlayer(0);
	TestEqual(TEXT("Last distant target leaving releases the turn"), Board.Phase(), ETurnPhase::ResolvingTile);
	Board.Destroy();
	return true;
}

#endif
