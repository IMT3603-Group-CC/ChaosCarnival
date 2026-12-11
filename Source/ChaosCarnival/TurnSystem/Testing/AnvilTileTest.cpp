#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Tiles/FallingAnvil.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAnvilTileTest, "ChaosCarnival.Board.AnvilTile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAnvilTileTest::RunTest(const FString& Parameters)
{
	FItemTestBoard Board;
	if (!Board.Build(*this, 4, 2, {}))
	{
		Board.Destroy();
		return false;
	}
	Board.Tiles[1]->Tags.Add(TEXT("AnvilTile"));
	Board.Tiles[2]->Tags.Add(TEXT("AnvilTile"));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		auto* Pawn = Board.Players[Index]->GetCharacter();
		Board.States[Index]->ApplyCharacterToPawn(Pawn);
		auto* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
		auto* Body = Pawn->GetMesh();
		auto Playing = [Body]() -> UAnimationAsset*
		{
			auto* Node = Body->GetSingleNodeInstance();
			return Node ? Node->GetCurrentAsset() : nullptr;
		};
		auto* Health = Board.States[Index]->GetHealthComponent();
		if (Index == 1)
		{
			FDamageInfo Setup;
			Setup.Amount = Health->GetHealth() - 20;
			Health->ApplyDamage(Setup);
		}
		const int32 Before = Health->GetHealth();
		Board.Manager->SkipItem(Index);
		Board.Move(Index, 2);
		TestEqual(TEXT("Passing a trap and landing cause no damage before impact"), Health->GetHealth(), Before);
		if (Board.Phase() == ETurnPhase::ResolvingTile)
		{
			TestFalse(TEXT("A missed roll spawns no anvil"), static_cast<bool>(TActorIterator<AFallingAnvil>(Board.World)));
			Board.Manager->DropAnvil(*Board.States[Index]); // Exercise impact even when the random roll missed.
		}
		TActorIterator<AFallingAnvil> It(Board.World);
		if (!TestTrue(TEXT("An anvil is falling"), static_cast<bool>(It))) break;
		AFallingAnvil* Anvil = *It;
		auto* Model = Anvil->FindComponentByClass<UStaticMeshComponent>();
		if (!TestTrue(TEXT("Anvil mesh loads"), Model && Model->GetStaticMesh() != nullptr)) break;
		const double StartHeight = Model->GetComponentLocation().Z;
		Board.Manager->OnTileResolved();
		TestEqual(TEXT("The turn cannot end before the impact"), Board.Phase(), ETurnPhase::DroppingAnvil);
		Board.World->TimeSeconds += 0.35;
		Anvil->Tick(0.35f);
		TestTrue(TEXT("Mesh descends"), Model->GetComponentLocation().Z < StartHeight);
		TestEqual(TEXT("Still airborne"), Health->GetHealth(), Before);
		Board.World->TimeSeconds += 0.4;
		{
			// Allow the death delegate to run in the isolated test world.
			FEditorScriptExecutionGuard ScriptGuard;
			Anvil->Tick(0.4f);
		}
		TestEqual(TEXT("Impact costs 20 HP"), Health->GetHealth(), Before - 20);
		TestEqual(TEXT("Impact plays the fall"), GetNameSafe(Playing()), FString(TEXT("A_CC_AnvilFall")));
		TestEqual(TEXT("Damage is attributed to the landing tile"), Health->GetLastDamageInfo().DamageCauser.Get(), Board.Tiles[2]);
		Board.World->TimeSeconds += 0.25;
		Anvil->Tick(0.25f);
		TestTrue(TEXT("The finished anvil is removed"), !IsValid(Anvil) || Anvil->IsActorBeingDestroyed());
		TestEqual(TEXT("The hit applies once"), Health->GetHealth(), Before - 20);
		Body->Stop();
		Movement->TickComponent(0.f, LEVELTICK_All, nullptr);
		if (Index == 0)
		{
			TestEqual(TEXT("Survivor starts getting up"), GetNameSafe(Playing()), FString(TEXT("A_CC_AnvilStand")));
			Board.Manager->OnTileResolved();
			TestEqual(TEXT("Turn waits for the player to stand"), Board.Phase(), ETurnPhase::DroppingAnvil);
			Body->Stop();
			Movement->TickComponent(0.f, LEVELTICK_All, nullptr);
			TestTrue(TEXT("Standing player returns to idle"), Playing() && Playing() == Movement->IdleAnimation);
			Movement->MulticastAnvilImpact(true, false);
			TestTrue(TEXT("A shielded player stays upright"), Playing() == Movement->IdleAnimation);
			++GFrameCounter;
			Board.World->GetTimerManager().Tick(0.f);
			++GFrameCounter;
			Board.World->GetTimerManager().Tick(Movement->GetAnvilReactionDuration() + 0.1f);
			Board.Manager->OnTileResolved();
		}
		else
		{
			TestEqual(TEXT("A knocked-out player stays down"), GetNameSafe(Playing()), FString(TEXT("A_CC_AnvilFall")));
		}
	}
	TestEqual(TEXT("A lethal impact ends the match"), Board.Phase(), ETurnPhase::GameOver);
	Board.Destroy();
	return true;
}

#endif
