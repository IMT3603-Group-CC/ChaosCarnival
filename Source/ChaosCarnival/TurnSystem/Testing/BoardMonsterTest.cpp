#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "TurnSystem/BoardPathTypes.h"
#include "Monsters/BoardMonsterManager.h"
#include "Monsters/BoardMonster.h"
#include "Monsters/MonsterSpawnCamera.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Minigames/MinigameManager.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Tiles/TileManager.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardMonsterAnimationTest, "ChaosCarnival.Board.Monsters.Animation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBoardMonsterAnimationTest::RunTest(const FString&)
{
	FMonsterBoard B;
	if (!B.Setup(*this, 0)) return false;
	auto* Hunter = B.World->SpawnActor<AGallowgrin>();
	auto* Charger = B.World->SpawnActor<AKnellmare>();
	auto* Blocker = B.World->SpawnActor<AThornmantle>();
	Hunter->DispatchBeginPlay();
	Charger->DispatchBeginPlay();
	Blocker->DispatchBeginPlay();
	auto Check = [this](ABoardMonster* Monster, EMonsterState State, const TCHAR* Name, FName Bone, bool bLoop)
	{
		Monster->SetState(State);
		auto* Mesh = Monster->Body.Get();
		auto* Player = Mesh->GetSingleNodeInstance();
		if (!TestNotNull(Name, Player) || !TestEqual(Name, GetNameSafe(Player->GetCurrentAsset()), FString(Name))) return;
		TestEqual(TEXT("Action uses its intended loop mode"), Player->IsLooping(), bLoop);
		auto Sample = [Mesh, Bone](float Time)
		{
			Mesh->SetPosition(Time, false);
			Mesh->TickAnimation(0, false);
			Mesh->RefreshBoneTransforms();
			return Mesh->GetSocketTransform(Bone, RTS_ParentBoneSpace).GetRotation();
		};
		const FQuat Start = Sample(0);
		TestTrue(FString::Printf(TEXT("%s moves %s"), Name, *Bone.ToString()),
		         Start.AngularDistance(Sample(Player->GetLength() * .25f)) > FMath::DegreesToRadians(2.));
	};
	Check(Hunter, EMonsterState::Pursuing, TEXT("Gallowgrin_Stride"), TEXT("Thigh_R"), true);
	Check(Hunter, EMonsterState::Attacking, TEXT("Gallowgrin_Bite"), TEXT("Head"), false);
	Check(Charger, EMonsterState::LiningUp, TEXT("Knellmare_Paw"), TEXT("FrontNear"), true);
	Check(Charger, EMonsterState::Charging, TEXT("Knellmare_Gallop"), TEXT("FrontNear"), true);
	Check(Charger, EMonsterState::Headbutting, TEXT("Knellmare_Headbutt"), TEXT("Skull"), false);
	Check(Blocker, EMonsterState::Blocking, TEXT("Thornmantle_Brace"), TEXT("Wing_R"), true);
	return true;
}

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
	TestTrue(TEXT("The spawn caption follows the revealed monster"), Shot->GetShownMonster() == Monster);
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
	B.World->TimeSeconds += .3;
	TestFalse(TEXT("The reveal ends at its deadline"), Shot->ModifyCamera(0, View));
	TestNull(TEXT("The spawn caption clears when the player camera returns"), Shot->GetShownMonster());
	Shot->Show(*Monster, B.World->GetTimeSeconds() + 2);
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
	M->RescueTiles.Add(B.Tiles[5]);
	M->DispatchBeginPlay();
	auto CheckRescueTiles = [this, M](const TCHAR* Stage, bool bActive)
	{
		for (AActor* Tile : M->RescueTiles)
		{
			auto* Mesh = Tile->FindComponentByClass<UStaticMeshComponent>();
			if (TestNotNull(TEXT("Rescue tile has a mesh"), Mesh))
				TestEqual(Stage, GetNameSafe(Mesh->GetMaterial(0)), FString(bActive ? TEXT("M_Tile_Rescue") : TEXT("M_Tile_Rescue_Inactive")));
		}
	};
	CheckRescueTiles(TEXT("Rescue starts inactive"), false);
	B.States[0]->SetPlayerName(TEXT("Alex"));
	const int32 Before = B.States[0]->GetHealthComponent()->GetHealth();
	B.LandFrom(0);
	auto* Hunter = Cast<AGallowgrin>(M->ActiveMonster);
	if (!TestNotNull(TEXT("Spawned hunter through a normal landing"), Hunter))
		return false;
	CheckRescueTiles(TEXT("First hunter activates rescue"), true);
	TestTrue(TEXT("Hunter status names the player who landed"), Hunter->Status().ToString().Contains(TEXT("Alex")));
	TestFalse(TEXT("Duplicate landing ignored during monster action"), M->StartLanding(B.States[0]));
	B.Advance(1.f);
	TestEqual(TEXT("Hunter stays on its spawn tile during the camera reveal"), Hunter->State, EMonsterState::Spawning);
	TestTrue(TEXT("Camera frames the original position before the hunt"), Hunter->CurrentTile == B.Tiles[0]);
	APawn* TargetPawn = B.Players[0]->GetPawn();
	TargetPawn->SetActorRotation(FRotator(0, 135, 0));
	B.Advance(M->SpawnCameraSeconds);
	TestEqual(TEXT("Hunter pursues before the bite"), Hunter->State, EMonsterState::Pursuing);
	B.Advance(1.f);
	TestEqual(TEXT("Hunter bites on arrival"), Hunter->State, EMonsterState::Attacking);
	TestTrue(TEXT("The biting model faces the same way as the target pawn"),
	         (-Hunter->Body->GetRightVector()).Equals(TargetPawn->GetActorForwardVector(), .001));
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
	TestTrue(TEXT("A second hunter spawns alongside the first"),
	         M->Monsters.Num() == 2 && M->Monsters.Contains(Hunter) && M->ActiveMonster != Hunter);
	TestEqual(TEXT("Attack cooldown prevents another hit"), B.States[0]->GetHealthComponent()->GetHealth(),
	          Before - 10);
	B.Manager->OnTileResolved();
	B.States[2]->CurrentTile = B.Tiles[2];
	TestTrue(TEXT("Second player's strike defeats the hunter"), M->Strike(B.Players[2], Hunter, Round));
	TestTrue(TEXT("Defeat removes only the struck hunter"), M->Monsters.Num() == 1 && !M->Monsters.Contains(Hunter));
	CheckRescueTiles(TEXT("Rescue stays active while a hunter remains"), true);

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
	TestTrue(TEXT("Hunter status follows the new target"), Hunter->Status().ToString().Contains(TEXT("Alex")));
	B.LandFrom(6);
	TestNull(TEXT("Stepping onto rescue defeats the hunter"), M->ActiveMonster.Get());
	CheckRescueTiles(TEXT("Rescue deactivates after the last hunter leaves"), false);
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
	M->ChargeDistance = 100000.f;
	M->KnockbackRangeTiles = 2;
	B.LandFrom(0);
	auto* First = Cast<AKnellmare>(M->ActiveMonster);
	if (!TestNotNull(TEXT("Knellmare spawns even on a short approach"), First))
		return false;
	TestNotNull(TEXT("Knellmare has a visible mesh"), First->Body->GetSkeletalMeshAsset());
	TestEqual(TEXT("Charger targets the triggering player"), M->ActiveMonster->TargetIndex, 0);
	B.FinishMonster();
	TestEqual(TEXT("Knellmare lines up before the turn ends"), First->State, EMonsterState::LiningUp);
	B.Manager->OnTileResolved();
	for (int32 Step = 0; Step < 10 && First->State != EMonsterState::LaunchingPlayer; ++Step)
		B.Advance(1.f);
	TestEqual(TEXT("Knellmare launches on the triggering turn"), First->State, EMonsterState::LaunchingPlayer);
	TestEqual(TEXT("The target keeps the turn while airborne"), B.ActivePlayer(), 0);
	AActor* Landing = B.States[0]->CurrentTile;
	TestTrue(TEXT("Launch reserves an empty, different non-activation tile"),
	         Landing != B.Tiles[1] && Landing != B.States[1]->CurrentTile && Landing != B.States[2]->CurrentTile &&
	             FBoardTileLinks::IsWalkable(Landing));
	B.FinishMonster();
	TestNull(TEXT("The charger leaves before the next turn"), M->ActiveMonster.Get());
	TestEqual(TEXT("The next player starts after touchdown"), B.ActivePlayer(), 1);
	TestEqual(TEXT("The next player can choose an item"), B.Phase(), ETurnPhase::ItemChoice);
	B.States[1]->SetPlayerName(TEXT("Robin"));
	TArray<FString> Messages;
	const FDelegateHandle Listener = B.Manager->OnSabotageReported.AddLambda(
		[&Messages](AChaosCarnivalPlayerState*, AChaosCarnivalPlayerState*, const FText& Message)
		{
			Messages.Add(Message.ToString());
		});
	B.LandFrom(0);
	B.Manager->OnSabotageReported.Remove(Listener);
	TestTrue(TEXT("The second player's spawn announcement uses their display name"),
	         Messages.Contains(FString(TEXT("Robin awakened Knellmare!"))));
	TestTrue(TEXT("The charge warning names the same player"),
	         Messages.Contains(FString(TEXT("Knellmare is lining up a charge at Robin!"))));
	B.FinishMonster();
	B.Manager->OnTileResolved();
	B.Tiles[1]->Tags.Add(TEXT("BoardBlocked"));
	B.FinishMonster();
	TestNull(TEXT("An obstructed charge releases the turn"), M->ActiveMonster.Get());
	TestTrue(TEXT("Target stays put on a failed charge"), B.States[1]->CurrentTile == B.Tiles[1]);
	TestEqual(TEXT("A failed charge still passes the turn"), B.ActivePlayer(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGallowgrinTurnTest, "ChaosCarnival.Board.Monsters.GallowgrinBeforeTurnSwitch",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGallowgrinTurnTest::RunTest(const FString&)
{
	FMonsterBoard B;
	if (!B.Setup(*this, 0)) return false;
	B.Monsters->HuntStepsPerLanding = 1;
	B.Monsters->SpawnTiles = {B.Tiles[7]};
	auto* Health = B.States[0]->GetHealthComponent();
	const int32 Before = Health->GetHealth();
	B.LandFrom(0);
	B.FinishMonster();
	TestEqual(TEXT("The first step falls short of the target"), Health->GetHealth(), Before);
	B.Manager->OnTileResolved();
	for (int32 Step = 0; Step < 10 && Health->GetHealth() == Before; ++Step)
		B.Advance(1.f);
	TestEqual(TEXT("The bite lands before the turn changes"), B.ActivePlayer(), 0);
	TestEqual(TEXT("The bite deals damage"), Health->GetHealth(), Before - B.Monsters->HunterDamage);
	B.FinishMonster();
	TestEqual(TEXT("The next player starts after the bite"), B.ActivePlayer(), 1);
	TestEqual(TEXT("The bite only hits once"), Health->GetHealth(), Before - B.Monsters->HunterDamage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKnellmareMinigameTest, "ChaosCarnival.Board.Monsters.KnellmareBeforeMinigame",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FKnellmareMinigameTest::RunTest(const FString&)
{
	const TGuardValue<TSoftObjectPtr<UWorld>> LevelOverride(GetMutableDefault<UChaosCarnivalSettings>()->MinigameLevelOverride,
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Minigames/HighStriker/L_HighStriker.L_HighStriker"))));
	auto AddMinigames = [](FMonsterBoard& B)
	{
		auto* GameState = B.World->SpawnActor<AChaosCarnivalGameState>();
		B.World->SetGameState(GameState);
		for (auto* Player : B.States) GameState->AddPlayerState(Player);
		B.Manager->MinigameManager = B.World->SpawnActor<AMinigameManager>();
		return B.Manager->MinigameManager.Get();
	};
	for (const bool bTileMinigame : {true, false})
	{
		FMonsterBoard B;
		if (!B.Setup(*this, 1)) return false;
		auto* Minigames = AddMinigames(B);
		if (bTileMinigame)
			B.Tiles[1]->Tags.Add(B.Monsters->TileManager->MinigameTileTag);
		else
		{
			B.LandFrom(2);
			B.Manager->OnTileResolved();
			B.LandFrom(3);
			B.Manager->OnTileResolved();
		}

		const int32 TargetIndex = B.ActivePlayer();
		auto* Target = B.States[TargetIndex];
		APawn* Pawn = B.Players[TargetIndex]->GetPawn();
		auto* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
		if (!TestNotNull(TEXT("Target has board movement"), Movement)) return false;
		B.LandFrom(0);
		auto* Charger = Cast<AKnellmare>(B.Monsters->ActiveMonster);
		if (!TestNotNull(TEXT("Knellmare spawns before the minigame"), Charger)) return false;
		B.Advance(B.Monsters->SpawnCameraSeconds + .1f);
		if (!bTileMinigame) B.Manager->OnTileResolved();
		for (int32 Step = 0; Step < 100 && Charger->State != EMonsterState::LaunchingPlayer; ++Step)
			B.Advance(.1f);
		TestEqual(TEXT("The charge reaches its target"), Charger->State, EMonsterState::LaunchingPlayer);
		TestTrue(TEXT("The player is launched onto a different tile"), Target->CurrentTile != B.Tiles[1]);
		B.Advance(.5f);
		TestTrue(TEXT("The pawn is still airborne"), Movement->IsKnockedBack());
		TestFalse(TEXT("The minigame waits while the player is airborne"), Minigames->IsPlayingMinigame());
		TestEqual(TEXT("The board still owns the launch"), B.Phase(), ETurnPhase::MonsterActing);
		B.Advance(.3f);
		TestTrue(TEXT("The minigame loads after the player lands"), Minigames->IsPlayingMinigame());
		TestFalse(TEXT("No launch remains to play on return"), Movement->IsKnockedBack());
		TestTrue(TEXT("The pawn reached its reserved tile"), Pawn->GetActorLocation().Equals(
			B.Manager->GetTileStandingLocation(Target->CurrentTile, TargetIndex)));
		TestTrue(TEXT("No charge carries into the next turn"), B.Monsters->Monsters.IsEmpty());
		TestEqual(TEXT("Play switches to the minigame"), B.Phase(), ETurnPhase::PlayingMinigame);
		TestEqual(TEXT("The transition remembers what triggered it"), B.Manager->bPlayingTileMinigame, bTileMinigame);
		AActor* Landing = Target->CurrentTile;
		B.Manager->HandleMinigameEnded();
		B.Advance(2.f);
		TestEqual(TEXT("The board resumes without another charge"), B.Phase(), ETurnPhase::ItemChoice);
		TestTrue(TEXT("The launch is final on return"), Target->CurrentTile == Landing && !Movement->IsKnockedBack());
	}
	{
		FMonsterBoard B;
		if (!B.Setup(*this, 1)) return false;
		auto* Minigames = AddMinigames(B);
		B.LandFrom(2);
		B.Manager->OnTileResolved();
		B.LandFrom(3);
		B.Manager->OnTileResolved();
		B.LandFrom(0);
		B.FinishMonster();
		B.Manager->OnTileResolved();
		for (int32 Step = 0; Step < 10 && B.States[2]->CurrentTile == B.Tiles[1]; ++Step)
			B.Advance(1.f);
		TestTrue(TEXT("The last player is launched before loading"), B.States[2]->CurrentTile != B.Tiles[1]);
		B.Manager->EliminatePlayer(2);
		TestFalse(TEXT("Ending the round mid-charge waits for Knellmare"), Minigames->IsPlayingMinigame());
		B.FinishMonster();
		TestTrue(TEXT("The interrupted turn still starts its minigame"), Minigames->IsPlayingMinigame());
	}
	for (const bool bBlocked : {false, true})
	{
		FMonsterBoard B;
		if (!B.Setup(*this, 0)) return false;
		auto* Minigames = AddMinigames(B);
		B.Monsters->HuntStepsPerLanding = 1;
		B.Monsters->SpawnTiles = {B.Tiles[7]};
		B.Tiles[1]->Tags.Add(B.Monsters->TileManager->MinigameTileTag);
		auto* Health = B.States[0]->GetHealthComponent();
		const int32 Before = Health->GetHealth();
		B.LandFrom(0);
		B.Advance(B.Monsters->SpawnCameraSeconds + .1f);
		if (bBlocked) B.Tiles[0]->Tags.Add(TEXT("BoardBlocked"));
		B.Advance(4.f);
		if (bBlocked)
		{
			TestTrue(TEXT("An unreachable target does not stall loading"), Minigames->IsPlayingMinigame());
			TestEqual(TEXT("No bite through a blocked route"), Health->GetHealth(), Before);
			continue;
		}
		TestFalse(TEXT("The curtain waits for the rest of the hunt"), Minigames->IsPlayingMinigame());
		B.FinishMonster();
		TestEqual(TEXT("Gallowgrin bites once before loading"), Health->GetHealth(), Before - B.Monsters->HunterDamage);
		TestTrue(TEXT("The minigame starts after the bite"), Minigames->IsPlayingMinigame());
	}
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
	TestTrue(TEXT("Safe branch selected"), M->BlockedTiles.Contains(B.Tiles[5]));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardMonsterGroupTest, "ChaosCarnival.Board.Monsters.Multiple",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBoardMonsterGroupTest::RunTest(const FString&)
{
	FMonsterBoard B;
	if (!B.Setup(*this, 2)) return false;
	auto* M = B.Monsters;
	B.LandFrom(0);
	B.FinishMonster();
	auto* First = M->ActiveMonster.Get();
	if (!TestNotNull(TEXT("First blocker spawned"), First)) return false;
	B.Manager->OnTileResolved();
	B.Link(2, 4);
	M->BlockableTiles.Add(B.Tiles[3]);
	B.LandFrom(0);
	B.FinishMonster();
	TestEqual(TEXT("Both blockers hold independent tiles"), M->BlockedTiles.Num(), 2);
	B.Manager->OnTileResolved();
	M->ThornmantleWeight = 1000000000.f;
	M->KnellmareWeight = 1;
	B.LandFrom(0);
	TestTrue(TEXT("A charger can spawn when every configured blocking tile is taken"),
	         M->Monsters.Num() == 3 && Cast<AKnellmare>(M->ActiveMonster));
	{
		FEditorScriptExecutionGuard ScriptGuard;
		First->Destroy();
	}
	TestEqual(TEXT("Removing one blocker unregisters it"), M->Monsters.Num(), 2);
	TestEqual(TEXT("One block remains registered"), M->BlockedTiles.Num(), 1);
	TestTrue(TEXT("The first block is released"), FBoardTileLinks::IsWalkable(B.Tiles[5]));
	TestFalse(TEXT("The other block stays in place"), FBoardTileLinks::IsWalkable(B.Tiles[3]));
	TestEqual(TEXT("Removing a bystander does not end the charger's turn"), B.Phase(), ETurnPhase::MonsterActing);
	B.FinishMonster();
	M->ResetMonsters();
	TestTrue(TEXT("Reset removes every monster and block"),
	         M->Monsters.IsEmpty() && M->BlockedTiles.IsEmpty() && FBoardTileLinks::IsWalkable(B.Tiles[3]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIslandKnellmareSpawnTest, "ChaosCarnival.Board.Monsters.IslandSpawns",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FIslandKnellmareSpawnTest::RunTest(const FString&)
{
	const UWorld* Island = LoadObject<UWorld>(nullptr, TEXT("/Game/FAB/Maps/RPGTinyFantasyForest/MP_Island.MP_Island"));
	if (!TestNotNull(TEXT("Island board loads"), Island)) return false;
	ABoardMonsterManager* Monsters = nullptr;
	ATurnManager* Turns = nullptr;
	ATileManager* Tiles = nullptr;
	for (AActor* Actor : Island->PersistentLevel->Actors)
	{
		if (auto* Board = Cast<ABoardMonsterManager>(Actor)) Monsters = Board;
		if (auto* Manager = Cast<ATurnManager>(Actor)) Turns = Manager;
		if (auto* Manager = Cast<ATileManager>(Actor)) Tiles = Manager;
	}
	if (!TestTrue(TEXT("Island has its board managers"), Monsters && Turns && Tiles)) return false;
	TGuardValue<TObjectPtr<ATurnManager>> UseTurns(Monsters->Turns, Turns);
	TGuardValue<TObjectPtr<ATileManager>> UseTiles(Monsters->TileManager, Tiles);
	TSet<AActor*> Rescues;
	for (AActor* Tile : Monsters->RescueTiles)
	{
		if (!TestNotNull(TEXT("Rescue tile exists"), Tile)) return false;
		Rescues.Add(Tile);
		TestFalse(TEXT("Rescue tiles have no ticket effect"),
		          Tile->ActorHasTag(Tiles->BlueTileTag) || Tile->ActorHasTag(Tiles->RedTileTag));
	}
	TestEqual(TEXT("The island has five distinct rescue tiles"), Rescues.Num(), 5);
	TestTrue(TEXT("Knellmare is enabled on the island"), Monsters->ChargerClass && Monsters->KnellmareWeight > 0);
	TestFalse(TEXT("Island has monster tiles"), Monsters->ActivationTiles.IsEmpty());
	for (AActor* Goal : Monsters->ActivationTiles)
		TestTrue(FString::Printf(TEXT("Knellmare has an approach to %s"), *GetNameSafe(Goal)),
		         IsValid(Goal) && Monsters->PickSpawn(Goal, true));
	AActor* FirstBlock = Monsters->PickBlockTile();
	if (!TestNotNull(TEXT("The island has a safe blocker tile"), FirstBlock)) return false;
	TGuardValue<TArray<FName>> RestoreTags(FirstBlock->Tags, FirstBlock->Tags);
	FirstBlock->Tags.AddUnique(FBoardTileLinks::ThornBlockTag);
	TestNotNull(TEXT("The island supports a second simultaneous route block"), Monsters->PickBlockTile());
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
	B.FinishMonster();
	B.Manager->OnTileResolved();
	for (int32 Step = 0; Step < 10 && M->ActiveMonster && M->ActiveMonster->State != EMonsterState::Headbutting; ++Step)
		B.Advance(1.f);
	if (!TestTrue(TEXT("Reached headbutt before reserving the launch"),
	              M->ActiveMonster && M->ActiveMonster->State == EMonsterState::Headbutting))
		return false;
	B.States[2]->CurrentTile = B.Tiles[3];
	B.FinishMonster();
	TestTrue(TEXT("Occupied destinations are rejected at impact"), B.States[0]->CurrentTile == B.Tiles[1]);
	TestNull(TEXT("Charger leaves after failed impact"), M->ActiveMonster.Get());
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
	TestTrue(TEXT("Cancelled windup cannot displace a player later"), B.States[B.ActivePlayer()]->CurrentTile == B.Tiles[1]);
	B.Manager->OnTileResolved();
	B.LandFrom(0);
	B.Manager->EliminatePlayer(1);
	B.Manager->EliminatePlayer(2);
	TestTrue(TEXT("Game ends on last player standing"), B.Manager->isGameOver());
	TestNull(TEXT("Game over removes current monster"), M->ActiveMonster.Get());
	TestTrue(TEXT("Game over clears the board blocks"), M->BlockedTiles.IsEmpty());
	return true;
}
#endif
