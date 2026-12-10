#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "TurnSystem/BoardPathTypes.h"
#include "Monsters/BoardMonsterManager.h"
#include "Monsters/BoardMonster.h"
#include "Monsters/MonsterSpawnCamera.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Tiles/TileManager.h"
#include "EngineUtils.h"
#include "UObject/Script.h"
#include "Movement/BoardPawnMovementComponent.h"

namespace
{
struct FMonsterBoard : FItemTestBoard
{
	ABoardMonsterManager* Monsters = nullptr;
	~FMonsterBoard()
	{
		Destroy();
	}

	void Link(int32 From, int32 To)
	{
		auto* Prop = FindFProperty<FArrayProperty>(Tiles[From]->GetClass(), TEXT("AdjacentSpaces"));
		FScriptArrayHelper Entries(Prop, Prop->ContainerPtrToValuePtr<void>(Tiles[From]));
		const int32 Index = Entries.AddValue();
		CastFieldChecked<FObjectPropertyBase>(Prop->Inner)->SetObjectPropertyValue(Entries.GetRawPtr(Index), Tiles[To]);
	}

	bool Setup(FAutomationTestBase& Test, int32 Kind)
	{
		if (!Build(Test, 8, 3, {}))
			return false;
		Link(7, 0);
		Link(4, 6);
		Monsters = World->SpawnActor<ABoardMonsterManager>();
		TActorIterator<ATileManager> TileManager(World);
		Monsters->Connect(Manager, *TileManager);
		Monsters->ActivationTiles = {Tiles[1]};
		Monsters->SpawnTiles = {Tiles[0]};
		Monsters->RescueTiles = {Tiles[7]};
		Monsters->BlockableTiles = {Tiles[5]};
		Monsters->ChargeDistance = 150;
		Monsters->GallowgrinWeight = Kind == 0;
		Monsters->KnellmareWeight = Kind == 1;
		Monsters->ThornmantleWeight = Kind == 2;
		States[1]->CurrentTile = Tiles[2];
		States[2]->CurrentTile = Tiles[6];
		return true;
	}

	void LandFrom(int32 From)
	{
		const int32 Index = ActivePlayer();
		States[Index]->CurrentTile = Tiles[From];
		Manager->SkipItem(Index);
		Move(Index, 1);
	}

	void Advance(float Seconds)
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(0);
		++GFrameCounter;
		World->GetTimerManager().Tick(Seconds);
	}

	void FinishMonster()
	{
		for (int32 Step = 0; Step < 30 && Phase() == ETurnPhase::MonsterActing; ++Step)
			Advance(2.f);
	}
};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardMonsterCameraTest, "ChaosCarnival.Board.Monsters.SpawnCamera",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBoardMonsterCameraTest::RunTest(const FString&)
{
	FMonsterBoard B;
	if (!B.Setup(*this, 2))
		return false;
	B.LandFrom(0);
	ABoardMonster* Monster = B.Monsters->ActiveMonster;
	if (!TestNotNull(TEXT("Blocker spawned on its branch"), Monster))
		return false;
	auto* Camera = B.World->SpawnActor<APlayerCameraManager>();
	auto* Shot = CastChecked<UMonsterSpawnCamera>(Camera->AddNewCameraModifier(UMonsterSpawnCamera::StaticClass()));
	Shot->Show(*Monster, B.World->GetTimeSeconds() + 2);
	FMinimalViewInfo View;
	TestTrue(TEXT("Reveal supplies the player's camera view"), Shot->ModifyCamera(0, View));
	const FVector ToTile = Monster->GetActorLocation() - View.Location;
	TestTrue(TEXT("Camera looks down at the monster's tile"),
	         ToTile.Z < 0 && FVector::DotProduct(ToTile.GetSafeNormal(), View.Rotation.Vector()) > .95);
	const FVector FirstView = View.Location;
	B.World->TimeSeconds += .6;
	Shot->ModifyCamera(0, View);
	const double MidZoomHeight = View.Location.Z;
	B.World->TimeSeconds += .8;
	Shot->ModifyCamera(0, View);
	TestTrue(TEXT("Thornmantle pulls back from its tile to map scale"),
	         MidZoomHeight > FirstView.Z && View.Location.Z > MidZoomHeight && View.Location.Z - FirstView.Z > 5000);
	const FVector Focus = Monster->GetActorLocation() + FVector(0, 0, 65);
	TestTrue(TEXT("The blocked location stays centered in the overview"),
	         FVector::DotProduct((Focus - View.Location).GetSafeNormal(), View.Rotation.Vector()) > .999);
	const FVector Overview = View.Location;
	B.World->TimeSeconds += .4;
	Shot->ModifyCamera(0, View);
	TestTrue(TEXT("Players get a steady overview before the camera returns"), View.Location.Equals(Overview));
	B.Monsters->ResetMonsters();
	View.Location = FVector(450, 900, 200);
	TestFalse(TEXT("Removing the monster releases the camera"), Shot->ModifyCamera(0, View));
	TestTrue(TEXT("The board's current viewpoint is preserved"), View.Location.Equals(FVector(450, 900, 200)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardGallowgrinTest, "ChaosCarnival.Board.Monsters.Gallowgrin",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBoardGallowgrinTest::RunTest(const FString&)
{
	FMonsterBoard B;
	if (!B.Setup(*this, 0))
		return false;
	auto* M = B.Monsters;
	M->HunterHealth = 20;
	const int32 Before = B.States[0]->GetHealthComponent()->GetHealth();
	B.LandFrom(0);
	auto* Hunter = Cast<AGallowgrin>(M->ActiveMonster);
	if (!TestNotNull(TEXT("Spawned hunter through a normal landing"), Hunter))
		return false;
	TestFalse(TEXT("Duplicate landing ignored during monster action"), M->StartLanding(B.States[0]));
	B.Advance(1.f);
	TestEqual(TEXT("Hunter stays on its spawn tile during the camera reveal"), Hunter->State, EMonsterState::Spawning);
	TestTrue(TEXT("Camera frames the original position before the hunt"), Hunter->CurrentTile == B.Tiles[0]);
	B.FinishMonster();
	TestEqual(TEXT("Owner loses exactly ten HP"), B.States[0]->GetHealthComponent()->GetHealth(), Before - 10);
	TestEqual(TEXT("Hunter arrives on target's logical tile"), Hunter->CurrentTile.Get(), B.Tiles[1]);
	TestTrue(TEXT("Model arrives with the logical tile"),
	         Hunter->GetActorLocation().Equals(B.Tiles[1]->GetActorLocation()));
	B.Manager->OnTileResolved();
	const int32 Round = B.Manager->GetRoundNumber();
	TestFalse(TEXT("Inactive player cannot attack"), M->Strike(B.Players[0], Hunter, Round));
	TestFalse(TEXT("Stale attack ignored"), M->Strike(B.Players[1], Hunter, Round - 1));
	TestTrue(TEXT("Adjacent player can strike"), M->Strike(B.Players[1], Hunter, Round));
	TestFalse(TEXT("Repeated strike ignored"), M->Strike(B.Players[1], Hunter, Round));
	B.LandFrom(0);
	B.FinishMonster();
	TestTrue(TEXT("Landing on another activation keeps the same hunter"), M->ActiveMonster == Hunter);
	TestEqual(TEXT("Attack cooldown prevents another hit"), B.States[0]->GetHealthComponent()->GetHealth(),
	          Before - 10);
	B.Manager->OnTileResolved();
	B.States[2]->CurrentTile = B.Tiles[2];
	TestTrue(TEXT("Second player's strike defeats the hunter"), M->Strike(B.Players[2], Hunter, Round));
	TestNull(TEXT("Defeat releases the encounter immediately"), M->ActiveMonster.Get());

	B.LandFrom(0);
	B.FinishMonster();
	Hunter = Cast<AGallowgrin>(M->ActiveMonster);
	if (!TestNotNull(TEXT("Hunter can activate again"), Hunter))
		return false;
	{
		FEditorScriptExecutionGuard ScriptGuard;
		B.Manager->HandlePlayerLeft(B.Players[2]);
	}
	TestEqual(TEXT("Disconnect retargets nearest surviving player"), Hunter->TargetIndex, 0);
	B.LandFrom(6);
	TestNull(TEXT("Stepping onto rescue defeats the hunter"), M->ActiveMonster.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardKnellmareTest, "ChaosCarnival.Board.Monsters.Knellmare",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBoardKnellmareTest::RunTest(const FString&)
{
	FMonsterBoard B;
	if (!B.Setup(*this, 1))
		return false;
	auto* M = B.Monsters;
	M->CooldownRounds = 1;
	// Keep the loop's sole run-up tile free for the second activation.
	M->KnockbackRangeTiles = 2;
	B.LandFrom(0);
	if (!TestNotNull(TEXT("Spawned charger"), Cast<AKnellmare>(M->ActiveMonster)))
		return false;
	TestEqual(TEXT("Charger targets the triggering player"), M->ActiveMonster->TargetIndex, 0);
	B.FinishMonster();
	AActor* Landing = B.States[0]->CurrentTile;
	TestTrue(TEXT("Launch reserves an empty, different non-activation tile"),
	         Landing != B.Tiles[1] && Landing != B.States[1]->CurrentTile && Landing != B.States[2]->CurrentTile &&
	             FBoardTileLinks::IsWalkable(Landing));
	TestNull(TEXT("Charge finishes and despawns"), M->ActiveMonster.Get());
	TestEqual(TEXT("Ending the charge releases the turn"), B.Phase(), ETurnPhase::ResolvingTile);
	B.Manager->OnTileResolved();
	B.LandFrom(0);
	TestNull(TEXT("Cooldown prevents a same-round activation"), M->ActiveMonster.Get());
	B.Manager->OnTileResolved();
	M->ResetMonsters();
	B.LandFrom(0);
	if (!TestNotNull(TEXT("Reset clears cooldown"), M->ActiveMonster.Get()))
		return false;
	B.Tiles[1]->Tags.Add(TEXT("BoardBlocked"));
	B.FinishMonster();
	TestNull(TEXT("An obstructed charge releases the turn"), M->ActiveMonster.Get());
	TestTrue(TEXT("Target stays put on a failed charge"), B.States[2]->CurrentTile == B.Tiles[1]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardThornmantleTest, "ChaosCarnival.Board.Monsters.Thornmantle",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBoardThornmantleTest::RunTest(const FString&)
{
	FMonsterBoard B;
	if (!B.Setup(*this, 2))
		return false;
	auto* M = B.Monsters;
	M->BlockableTiles.Add(B.Tiles[2]);
	TestFalse(TEXT("Occupied candidate rejected"), M->SafeToBlock(B.Tiles[2]));
	M->BlockableTiles.Add(B.Tiles[3]);
	TestFalse(TEXT("A candidate that creates a dead end is rejected"), M->SafeToBlock(B.Tiles[3]));
	B.Tiles[5]->Tags.Add(TEXT("ShopTile"));
	TestFalse(TEXT("A block may not remove access to a shop"), M->SafeToBlock(B.Tiles[5]));
	B.Tiles[5]->Tags.Remove(TEXT("ShopTile"));
	B.Tiles[6]->SetActorLocation(B.Tiles[5]->GetActorLocation() + FVector(0, 300, 50));
	B.LandFrom(0);
	B.FinishMonster();
	auto* Blocker = Cast<AThornmantle>(M->ActiveMonster);
	if (!TestNotNull(TEXT("Spawned blocker"), Blocker))
		return false;
	TestEqual(TEXT("Safe branch selected"), M->BlockedTile.Get(), B.Tiles[5]);
	TestTrue(TEXT("Thornmantle faces away from the next tile and stays upright"),
	         (-Blocker->Body->GetRightVector()).Equals(-FVector::RightVector, .001));
	TestFalse(TEXT("Blocked branch removed from movement"),
	          FBoardTileLinks::GetNextTiles(B.Tiles[4]).Contains(B.Tiles[5]));
	B.Manager->OnTileResolved();
	B.LandFrom(4);
	TestTrue(TEXT("Real board move takes alternate route"), B.States[1]->CurrentTile == B.Tiles[6]);
	B.Manager->OnTileResolved();
	for (int32 Turn = 0; Turn < 7; ++Turn)
	{
		B.LandFrom(1);
		B.Manager->OnTileResolved();
		if (Turn == 0)
			TestEqual(TEXT("Partial activation round does not count"), Blocker->RoundsLeft, 2);
		if (Turn == 3)
			TestEqual(TEXT("One complete round consumed"), Blocker->RoundsLeft, 1);
	}
	TestNull(TEXT("Two complete rounds release the monster"), M->ActiveMonster.Get());
	TestTrue(TEXT("Original branch restored"), FBoardTileLinks::GetNextTiles(B.Tiles[4]).Contains(B.Tiles[5]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardMonsterCleanupTest, "ChaosCarnival.Board.Monsters.Interruptions",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBoardMonsterCleanupTest::RunTest(const FString&)
{
	FEditorScriptExecutionGuard ScriptGuard;
	FMonsterBoard B;
	if (!B.Setup(*this, 1))
		return false;
	auto* M = B.Monsters;
	M->KnockbackRangeTiles = 2;
	B.LandFrom(0);
	for (int32 Step = 0; Step < 10 && M->ActiveMonster && M->ActiveMonster->State != EMonsterState::Headbutting; ++Step)
		B.Advance(1.f);
	if (!TestTrue(TEXT("Reached headbutt before reserving the launch"),
	              M->ActiveMonster && M->ActiveMonster->State == EMonsterState::Headbutting))
		return false;
	B.States[2]->CurrentTile = B.Tiles[3];
	B.FinishMonster();
	TestTrue(TEXT("Occupied destinations are rejected at impact"), B.States[0]->CurrentTile == B.Tiles[1]);
	TestNull(TEXT("Charger leaves after failed impact"), M->ActiveMonster.Get());
	B.Manager->OnTileResolved();
	B.LandFrom(0);
	if (!TestNotNull(TEXT("Second monster active"), M->ActiveMonster.Get()))
		return false;
	M->ActiveMonster->Destroy();
	TestNull(TEXT("External destruction releases activation"), M->ActiveMonster.Get());
	TestEqual(TEXT("External destruction releases the turn"), B.Phase(), ETurnPhase::ResolvingTile);
	B.Manager->OnTileResolved();
	B.LandFrom(0);
	M->ResetMonsters();
	TestNull(TEXT("Reset clears actor and action timer"), M->ActiveMonster.Get());
	TestEqual(TEXT("Reset during action restores the landing phase"), B.Phase(), ETurnPhase::ResolvingTile);
	B.Advance(5.f);
	TestTrue(TEXT("Cancelled windup cannot displace a player later"), B.States[2]->CurrentTile == B.Tiles[1]);
	B.Manager->OnTileResolved();
	B.LandFrom(0);
	B.Manager->EliminatePlayer(1);
	B.Manager->EliminatePlayer(2);
	TestTrue(TEXT("Game ends on last player standing"), B.Manager->isGameOver());
	TestNull(TEXT("Game over removes current monster"), M->ActiveMonster.Get());
	TestNull(TEXT("Game over clears the board block"), M->BlockedTile.Get());
	return true;
}
#endif
