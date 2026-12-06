#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Items/ItemActionComponent.h"
#include "Items/TrapItemDefinition.h"
#include "Items/TrapMarker.h"
#include "Items/UtilityItemDefinition.h"
#include "Items/WeaponItemDefinition.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Shop/ChaosShopCatalog.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "TimerManager.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemActionTest,
	"ChaosCarnival.Items.ItemActions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace ItemActionTest
{
	const TCHAR* CharacterModel = TEXT("/Game/ChaosCarnavial/Characters/BaronRingmaster/SK_CC_BaronRingmaster.SK_CC_BaronRingmaster");

	/** Gives a test pawn a carnival character's model, turned like ApplyCharacterToPawn turns it. */
	USkeletalMeshComponent* ShowCharacter(APawn* Pawn)
	{
		const ACharacter* Character = Cast<ACharacter>(Pawn);
		USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
		if (Body)
		{
			Body->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr, CharacterModel));
			Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		}
		return Body;
	}

	int32 CountPieces(const AActor* Actor)
	{
		TArray<UStaticMeshComponent*> Pieces;
		Actor->GetComponents(Pieces);
		return Pieces.Num();
	}
}

/**
 * Every item plays its use animation, with its own animated model, before it takes effect. The turn waits for the
 * hit to land and for the action to end. Hits show on the victim, traps wait on the board where they were put down
 * and go off when triggered, the shield bubble stays until it blocks a hit, and the Spring-Loaded Surprise knocks
 * its victim back with a hop.
 */
bool FItemActionTest::RunTest(const FString& Parameters)
{
	using namespace ItemActionTest;
	const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
	const USkeleton* CharacterSkeleton = LoadObject<USkeleton>(nullptr,
		TEXT("/Game/ChaosCarnavial/Characters/SKEL_CC_Humanoid.SKEL_CC_Humanoid"));
	if (!TestNotNull(TEXT("Carnival character skeleton"), CharacterSkeleton))
	{
		return false;
	}

	// Every item has a use action that fits the carnival characters, and a hit that lands during it.
	for (UItemDefinition* Item : Items)
	{
		const FItemAction& Action = Item->UseAction;
		const FString Name = Item->Name.ToString();
		UAnimSequence* CharacterAnimation = Action.CharacterAnimation.LoadSynchronous();
		USkeletalMesh* Model = Action.ItemModel.LoadSynchronous();
		UAnimSequence* ModelAnimation = Action.ItemAnimation.LoadSynchronous();
		if (!TestTrue(*FString::Printf(TEXT("%s has a use action"), *Name), CharacterAnimation && Model && ModelAnimation))
		{
			continue;
		}
		TestTrue(*FString::Printf(TEXT("%s's action moves the carnival characters"), *Name),
			CharacterAnimation->GetSkeleton() == CharacterSkeleton);
		TestTrue(*FString::Printf(TEXT("%s's model animation fits its model"), *Name),
			ModelAnimation->GetSkeleton() == Model->GetSkeleton());
		TestTrue(*FString::Printf(TEXT("%s takes effect during its action"), *Name),
			Action.EffectSeconds > 0.f && Action.EffectSeconds <= Action.Seconds);
		TestEqual(*FString::Printf(TEXT("%s waits for its character animation"), *Name),
			Action.Seconds, CharacterAnimation->GetPlayLength(), 0.05f);
		TestEqual(*FString::Printf(TEXT("%s waits for its model animation"), *Name),
			Action.Seconds, ModelAnimation->GetPlayLength(), 0.05f);

		if (const UTrapItemDefinition* Trap = Cast<UTrapItemDefinition>(Item))
		{
			const USkeletalMesh* TrapModel = Trap->TriggerModel.LoadSynchronous();
			const UAnimSequence* TrapAnimation = Trap->TriggerAnimation.LoadSynchronous();
			TestTrue(*FString::Printf(TEXT("%s waits on the board as a trap marker"), *Name),
				Trap->TrapActor.LoadSynchronous() == ATrapMarker::StaticClass());
			TestTrue(*FString::Printf(TEXT("%s has a trap model that goes off"), *Name),
				TrapModel && TrapAnimation && TrapAnimation->GetSkeleton() == TrapModel->GetSkeleton());
		}
	}

	UWeaponItemDefinition* Confetti = Cast<UWeaponItemDefinition>(Items[0]);
	UTrapItemDefinition* Mine = Cast<UTrapItemDefinition>(Items[3]);
	UUtilityItemDefinition* Bubble = Cast<UUtilityItemDefinition>(Items[6]);
	if (!TestTrue(TEXT("Catalog items"), Confetti && Mine && Bubble && Bubble->Effect == EUtilityEffect::Shield))
	{
		return false;
	}

	// This world never initializes its actors, which skips RPCs unless script may run outside play.
	FEditorScriptExecutionGuard ScriptGuard;
	FItemTestBoard Board;
	if (!Board.Build(*this, 8, 3, {Confetti, Mine}))
	{
		Board.Destroy();
		return false;
	}
	ATurnManager* Manager = Board.Manager;
	Manager->bPlayItemActions = true;
	FTimerManager& Timers = Manager->GetWorldTimerManager();
	TArray<USkeletalMeshComponent*> Bodies;
	for (AChaosCarnivalPlayerController* Player : Board.Players)
	{
		Bodies.Add(ShowCharacter(Player->GetPawn()));
	}
	if (!TestTrue(TEXT("Test pawns show a carnival character"), !Bodies.Contains(nullptr)))
	{
		Board.Destroy();
		return false;
	}

	// Player 1 fires the Confetti Cannon at player 2. Nothing happens until the confetti flies.
	UHealthComponent* Health = Board.States[1]->GetHealthComponent();
	const int32 HealthBefore = Health ? Health->GetHealth() : 0;
	TestTrue(TEXT("Confetti Cannon is used"), Manager->UseInventoryItem(0, Confetti, Board.States[1]));
	TestEqual(TEXT("The turn waits while the item is used"), Manager->CurrentPhase, ETurnPhase::UsingItem);
	TestEqual(TEXT("The hit hasn't landed yet"), Health ? Health->GetHealth() : 0, HealthBefore);
	TestTrue(TEXT("The turn waits for the hit"), Timers.IsTimerActive(Manager->ItemActionTimer));
	TestEqual(TEXT("The hit lands when the confetti flies"), Timers.GetTimerRemaining(Manager->ItemActionTimer),
		Confetti->UseAction.EffectSeconds, 0.01f);

	APawn* UserPawn = Board.Players[0]->GetPawn();
	const UItemActionComponent* UserAction = UserPawn->FindComponentByClass<UItemActionComponent>();
	const USkeletalMeshComponent* Cannon = UserAction ? UserAction->GetItemModel() : nullptr;
	TestTrue(TEXT("The user holds the cannon on their character"), Cannon
		&& Cannon->GetSkeletalMeshAsset() == Confetti->UseAction.ItemModel.Get() && Cannon->GetAttachParent() == Bodies[0]);
	UAnimSingleNodeInstance* UserAnimation = Bodies[0]->GetSingleNodeInstance();
	TestTrue(TEXT("The user's character plays the cannon action"), UserAnimation
		&& UserAnimation->GetCurrentAsset() == Confetti->UseAction.CharacterAnimation.Get() && !UserAnimation->IsLooping());

	Manager->ApplyPendingItem();
	TestEqual(TEXT("The hit lands"), Health ? Health->GetHealth() : 0, HealthBefore - Confetti->Magnitude);
	TestEqual(TEXT("The turn waits for the action to end"), Manager->CurrentPhase, ETurnPhase::UsingItem);
	TestEqual(TEXT("The action ends when its animation does"), Timers.GetTimerRemaining(Manager->ItemActionTimer),
		Confetti->UseAction.Seconds - Confetti->UseAction.EffectSeconds, 0.01f);
	const AActor* VictimPawn = Board.Players[1]->GetPawn();
	TestTrue(TEXT("Confetti bursts out of the victim"), VictimPawn->FindComponentByClass<UItemActionComponent>()
		&& CountPieces(VictimPawn) >= 10);
	Manager->FinishItemAction();
	TestEqual(TEXT("Then the turn moves on to the slot machine"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);
	Board.FinishTurn(0);

	// Player 2 drops a Popcorn Mine. It shows up where the action puts it down.
	Board.States[1]->CurrentTile = Board.Tiles[2];
	TestTrue(TEXT("Popcorn Mine is used"), Manager->UseInventoryItem(1, Mine, nullptr));
	TestFalse(TEXT("The mine is still in their hands"), Manager->HasTrap(Board.Tiles[2]));
	Manager->ApplyPendingItem();
	TestTrue(TEXT("The mine is down at the end of the action"), Manager->HasTrap(Board.Tiles[2]));
	TestEqual(TEXT("Putting down the mine ends the action"), Manager->CurrentPhase, ETurnPhase::ReadyForSlot);
	const FPlacedTrap* Placed = Manager->PlacedTraps.Find(Board.Tiles[2]);
	ATrapMarker* Marker = Placed ? Cast<ATrapMarker>(Placed->Marker) : nullptr;
	if (TestNotNull(TEXT("The mine waits on the board"), Marker))
	{
		TestTrue(TEXT("It shows the mine"), Marker->GetTrap() == Mine
			&& Marker->GetModel()->GetSkeletalMeshAsset() == Mine->TriggerModel.Get());
		const FVector Expected = Bodies[1]->GetComponentTransform().TransformPosition(Mine->DropOffset);
		TestTrue(TEXT("It is where the action put it down"), Marker->GetActorLocation().Equals(Expected, 0.1f));

		// Player 3 sets it off: it goes off for everyone to see, then removes itself.
		UHealthComponent* VictimHealth = Board.States[2]->GetHealthComponent();
		const int32 VictimBefore = VictimHealth ? VictimHealth->GetHealth() : 0;
		Manager->TriggerTrap(2, Board.Tiles[2]);
		TestTrue(TEXT("The mine goes off"), Marker->HasGoneOff() && IsValid(Marker) && Marker->GetLifeSpan() > 0.f);
		TestFalse(TEXT("The mine is used up"), Manager->HasTrap(Board.Tiles[2]));
		TestEqual(TEXT("The mine hurts"), VictimHealth ? VictimHealth->GetHealth() : 0, VictimBefore - Mine->Magnitude);
	}

	// The bubble stays up after its action, until it blocks the player's last shielded hit.
	UItemActionComponent* Action = UItemActionComponent::FindOrAdd(UserPawn);
	Action->PlayUse(*Bubble, nullptr);
	USkeletalMeshComponent* BubbleModel = Action->GetItemModel();
	TestNotNull(TEXT("Blowing the bubble shows the wand and bubble"), BubbleModel);
	Action->TickComponent(Bubble->UseAction.Seconds + 0.1f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("The action ends"), Action->IsPlayingUse());
	TestTrue(TEXT("The bubble stays around the player"), Action->GetShield() == BubbleModel && Action->GetItemModel() == nullptr);
	Action->PlayHit(*Confetti, 1, true);
	TestNotNull(TEXT("The bubble stays while shields are left"), Action->GetShield());
	Action->PlayHit(*Confetti, 0, true);
	Action->TickComponent(0.5f, LEVELTICK_All, nullptr);
	TestNull(TEXT("The bubble pops when its last hit is blocked"), Action->GetShield());
	Board.Destroy();

	// A board player plays the action on their character, then goes back to their idle.
	UClass* PlayerClass = LoadClass<ACharacter>(nullptr, TEXT("/Game/ChaosCarnavial/Blueprints/BP_CCplayer.BP_CCplayer_C"));
	if (!TestNotNull(TEXT("Board player Blueprint"), PlayerClass))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACharacter* Player = World->SpawnActor<ACharacter>(PlayerClass, FVector(0.f, 0.f, 90.f), FRotator::ZeroRotator, Spawn);
	USkeletalMeshComponent* Body = ShowCharacter(Player);
	if (TestNotNull(TEXT("Board player has a body"), Body))
	{
		// The TurnManager gives board players their board movement when they join.
		UBoardPawnMovementComponent* Movement = NewObject<UBoardPawnMovementComponent>(Player);
		Movement->RegisterComponent();
		UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr,
			TEXT("/Game/ChaosCarnavial/Characters/BaronRingmaster/Anim_BaronRingmaster_Idle.Anim_BaronRingmaster_Idle"));
		Movement->SetAnimations(Idle, Idle);
		Action = UItemActionComponent::FindOrAdd(Player);
		Action->PlayUse(*Confetti, nullptr);
		UAnimSingleNodeInstance* Animation = Body->GetSingleNodeInstance();
		TestTrue(TEXT("The board player plays the use action"), Animation
			&& Animation->GetCurrentAsset() == Confetti->UseAction.CharacterAnimation.Get());
		Action->TickComponent(Confetti->UseAction.Seconds + 0.1f, LEVELTICK_All, nullptr);
		Animation = Body->GetSingleNodeInstance();
		TestTrue(TEXT("Then goes back to their idle"), Animation && Animation->GetCurrentAsset() == Idle);
		TestNull(TEXT("And puts the cannon away"), Action->GetItemModel());

		// Knocked back: hops back over the board without turning round, and lands where it was sent.
		const FVector Start = Player->GetActorLocation();
		const FRotator Facing = Player->GetActorRotation();
		const FVector Destination = Start - FVector(600.f, 0.f, 0.f);
		Movement->KnockBack(Destination, 1.0f);
		TestTrue(TEXT("A knock back takes a moment"), Movement->IsMoving() && Player->GetActorLocation().Equals(Start, 0.1f));
		World->TimeSeconds += 0.5;
		Movement->TickComponent(0.5f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Halfway back the player is up in the air"), Player->GetActorLocation().Equals(
			FMath::Lerp(Start, Destination, 0.5f) + FVector(0.f, 0.f, Movement->KnockBackHopHeight), 0.1f));
		TestTrue(TEXT("The player doesn't turn round"), Player->GetActorRotation().Equals(Facing));
		World->TimeSeconds += 0.6;
		Movement->TickComponent(0.6f, LEVELTICK_All, nullptr);
		TestFalse(TEXT("The player lands"), Movement->IsMoving());
		TestTrue(TEXT("Where they were knocked back to"), Player->GetActorLocation().Equals(Destination, 0.1f));
	}
	World->DestroyWorld(false);
	return true;
}

#endif
