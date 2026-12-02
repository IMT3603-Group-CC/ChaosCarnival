#if WITH_DEV_AUTOMATION_TESTS
#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Tiles/TileManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Components/StaticMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardPortalTest, "ChaosCarnival.Board.ForcedPortal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoardPortalTest::RunTest(const FString& Parameters)
{
	FItemTestBoard Board;
	if (!Board.Build(*this, 6, 2, {})) return false;
	auto* Turns = Board.Manager;
	// Skip tile 2 by teleporting from tile 1 to tile 3. Tile 4 is the next regular step.
	auto& Portal = Turns->TileManager->Portal;
	Portal.EntranceTile = Board.Tiles[1];
	Portal.EntranceGate = Board.Tiles[2];
	Portal.ExitGate = Board.Tiles[5];
	Portal.ExitTile = Board.Tiles[3];
	Board.Tiles[1]->Tags.AddUnique(TEXT("BlueTile"));
	Board.Tiles[3]->Tags.AddUnique(TEXT("RedTile"));

	for (int32 Player = 0; Player < 2; ++Player)
	{
		const int32 Roll = Player + 1;
		APawn* Pawn = Board.Players[Player]->GetPawn();
		auto* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
		auto* State = Board.States[Player];
		auto* Tickets = State->GetTicketComponent();
		Tickets->AddTickets(10);
		const int32 Before = Tickets->GetTickets();
		Turns->SkipItem(Player);
		Turns->ActivateSlot(Player);
		Turns->OnSlotResult(Roll);
		Turns->StartNextTile();
		Turns->CompleteTileStep();
		TestTrue(TEXT("Entry forces portal travel"), Movement->IsPortalTravel());
		TestEqual(TEXT("The server waits for the gate animation"), Turns->GetCurrentPhase(), ETurnPhase::Moving);
		TestEqual(TEXT("No entry tile payout"), Tickets->GetTickets(), Before);
		TArray<UStaticMeshComponent*> Planes;
		Pawn->GetComponents(Planes);
		TestTrue(TEXT("Both gate surfaces are visible during transit"), Planes.Num() >= 2);
		Board.World->TimeSeconds += UBoardPawnMovementComponent::PortalDuration * 0.49;
		Movement->TickComponent(0, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Walks into the entrance"), FVector::Dist2D(Pawn->GetActorLocation(), Portal.EntranceGate->GetActorLocation()) < 5);
		Board.World->TimeSeconds += UBoardPawnMovementComponent::PortalDuration * 0.02;
		Movement->TickComponent(0, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Reappears at the exit gate"), FVector::Dist2D(Pawn->GetActorLocation(), Portal.ExitGate->GetActorLocation()) < 5);
		Turns->CompleteTileStep();
		TestFalse(TEXT("Portal animation finished"), Movement->IsPortalTravel());
		TestEqual(TEXT("Arrives on the exit tile"), State->CurrentTile.Get(), Board.Tiles[3]);
		TestEqual(TEXT("Only one roll step was spent"), Turns->PendingMovementSteps, Roll - 1);
		if (Roll == 1)
		{
			TestEqual(TEXT("Final step applies only the exit tile's red payout"), Tickets->GetTickets(), Before - 3);
			TestEqual(TEXT("Ends movement at the exit"), Turns->GetCurrentPhase(), ETurnPhase::ResolvingTile);
			Turns->OnTileResolved();
		}
		else
		{
			TestEqual(TEXT("Passing the exit does not resolve its landing effect"), Tickets->GetTickets(), Before);
			Turns->StartNextTile();
			Turns->CompleteTileStep();
			TestEqual(TEXT("Next paid step takes the exit tile's outgoing link"), State->CurrentTile.Get(), Board.Tiles[4]);
			TestEqual(TEXT("Resolves after the last regular step"), Turns->GetCurrentPhase(), ETurnPhase::ResolvingTile);
		}
	}
	Board.Destroy();
	return true;
}
#endif
