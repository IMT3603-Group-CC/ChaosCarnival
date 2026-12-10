#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/TurnManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerCharacterAnimComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "UI/CarnivalHudTypes.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerCharacterTest,
	"ChaosCarnival.Board.UniquePlayerCharacters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerCharacterTest::RunTest(const FString& Parameters)
{
	const TArray<FPlayerCharacterOption>& Characters = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters;
	const TArray<int32> Open = UChaosCarnivalSettings::GetOpenCharacters();
	if (!TestEqual(TEXT("Seven player characters are set up"), Characters.Num(), 7) ||
		!TestEqual(TEXT("Three of them are secret easter eggs"), Characters.Num() - Open.Num(), 3))
	{
		return false;
	}
	const int32 SecretCharacter = Characters.IndexOfByPredicate([](const FPlayerCharacterOption& Character) { return Character.bSecret; });
	for (const FPlayerCharacterOption& Character : Characters)
	{
		USkeletalMesh* Mesh = Character.Mesh.LoadSynchronous();
		UAnimSequence* Idle = Character.IdleAnimation.LoadSynchronous();
		UAnimSequence* Moving = Character.MovingAnimation.LoadSynchronous();
		UAnimSequence* Run = Character.RunAnimation.LoadSynchronous();
		UAnimSequence* Push = Character.PushAnimation.LoadSynchronous();
		if (!TestNotNull(*FString::Printf(TEXT("%s has a model"), *Character.DisplayName.ToString()), Mesh) ||
			!TestNotNull(TEXT("Character has an idle animation"), Idle) ||
			!TestNotNull(TEXT("Character has a moving animation"), Moving) ||
			!TestNotNull(TEXT("Character has a run animation"), Run) ||
			!TestNotNull(TEXT("Character has a push animation"), Push))
		{
			return false;
		}
		TestNotNull(*FString::Printf(TEXT("%s has a HUD portrait"), *Character.DisplayName.ToString()),
			Character.Portrait.LoadSynchronous());
		TestEqual(TEXT("Idle uses the model's skeleton"), Idle->GetSkeleton(), Mesh->GetSkeleton());
		TestEqual(TEXT("Moving uses the model's skeleton"), Moving->GetSkeleton(), Mesh->GetSkeleton());
		TestEqual(TEXT("Run uses the model's skeleton"), Run->GetSkeleton(), Mesh->GetSkeleton());
		TestEqual(TEXT("Push uses the model's skeleton"), Push->GetSkeleton(), Mesh->GetSkeleton());
		// Without this flag the game draws the default grey material instead of the costume.
		for (const FSkeletalMaterial& Slot : Mesh->GetMaterials())
		{
			const UMaterial* Material = Slot.MaterialInterface ? Slot.MaterialInterface->GetMaterial() : nullptr;
			TestTrue(*FString::Printf(TEXT("%s material %s is marked for skeletal meshes"),
					*Character.DisplayName.ToString(), *GetNameSafe(Material)),
				Material && Material->GetUsageByFlag(MATUSAGE_SkeletalMesh));
		}
	}

	// The HUD only updates a card whose data changed, so a character given later must count as a change.
	FCarnivalHudPlayerData NoCharacter;
	FCarnivalHudPlayerData WithCharacter;
	WithCharacter.CharacterIndex = 0;
	TestTrue(TEXT("Getting a character updates the HUD card"), NoCharacter != WithCharacter);

	UClass* PlayerClass = LoadClass<ACharacter>(nullptr,
		TEXT("/Game/ChaosCarnavial/Blueprints/BP_CCplayer.BP_CCplayer_C"));
	if (!TestNotNull(TEXT("Existing board player Blueprint"), PlayerClass)) return false;

	// Deal characters in several matches, so a random pick that repeats a character would show up.
	for (int32 Match = 0; Match < 5; ++Match)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		// Like a real level: spawned actors get PostInitializeComponents, where the PlayerState listens for new pawns.
		World->InitializeActorsForPlay(FURL());
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATurnManager* Manager = World->SpawnActor<ATurnManager>();
		Manager->PlayerCount = 4;
		Manager->StartTile = World->SpawnActor<AActor>();
		Manager->DispatchBeginPlay();

		TSet<int32> Used;
		TArray<AChaosCarnivalPlayerController*> Players;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
			AChaosCarnivalPlayerState* NewState = World->SpawnActor<AChaosCarnivalPlayerState>();
			PC->PlayerState = NewState;
			// In the last match the first player picked a secret character in the lobby.
			const bool bLobbySecret = Match == 4 && Index == 0;
			if (bLobbySecret)
			{
				NewState->SetCharacterIndex(SecretCharacter);
			}
			PC->Possess(World->SpawnActor<ACharacter>(PlayerClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn));
			if (bLobbySecret)
			{
				// Like on the board, where the pawn has begun play before it is registered. Its board movement,
				// added when it is registered, then asks for the character's animations.
				PC->GetPawn()->DispatchBeginPlay();
			}
			Manager->RegisterPlayer(PC);
			Players.Add(PC);

			const AChaosCarnivalPlayerState* State = PC->GetPlayerState<AChaosCarnivalPlayerState>();
			const int32 CharacterIndex = State->GetCharacterIndex();
			if (!TestTrue(TEXT("Registered player gets a character"), Characters.IsValidIndex(CharacterIndex))) continue;
			if (bLobbySecret)
			{
				TestEqual(TEXT("A secret character picked in the lobby is kept"), CharacterIndex, SecretCharacter);
			}
			else
			{
				TestTrue(TEXT("Secret characters are never given out at random"), Open.Contains(CharacterIndex));
			}
			TestFalse(TEXT("No two players get the same character"), Used.Contains(CharacterIndex));
			Used.Add(CharacterIndex);
			TestFalse(TEXT("Character has a name"), State->GetCharacterName().IsEmpty());

			const FPlayerCharacterOption& Character = Characters[CharacterIndex];
			const ACharacter* Pawn = Cast<ACharacter>(PC->GetPawn());
			const UBoardPawnMovementComponent* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
			TestTrue(TEXT("Board pawn stays on every machine during minigames"), Pawn->bAlwaysRelevant);
			TestEqual(TEXT("Board pawn shows the character's model"),
				Pawn->GetMesh()->GetSkeletalMeshAsset(), Character.Mesh.Get());
			// The models face their +Y; it must end up pointing where the pawn walks.
			TestTrue(TEXT("Character faces the way the pawn walks"),
				Pawn->GetMesh()->GetComponentTransform().TransformVectorNoScale(FVector::YAxisVector)
					.Equals(Pawn->GetActorForwardVector(), 0.001f));
			// Turning the model must not turn the board camera with it.
			if (const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>())
			{
				TestTrue(TEXT("Board camera starts looking the way the pawn faces"),
					Camera->GetForwardVector().GetSafeNormal2D().Equals(Pawn->GetActorForwardVector(), 0.001f));
			}
			if (TestNotNull(TEXT("Board pawn has board movement"), Movement))
			{
				TestEqual(TEXT("Board idle is the character's idle"), Movement->IdleAnimation.Get(), Character.IdleAnimation.Get());
				TestEqual(TEXT("Board moving is the character's walk"), Movement->MovingAnimation.Get(), Character.MovingAnimation.Get());
			}
			UAnimSingleNodeInstance* Playing = Pawn->GetMesh()->GetSingleNodeInstance();
			if (TestNotNull(TEXT("Board pawn plays an animation"), Playing))
			{
				TestEqual(TEXT("Board pawn plays the character's idle"), Playing->GetCurrentAsset(),
					static_cast<UAnimationAsset*>(Character.IdleAnimation.Get()));
			}
		}
		TestEqual(TEXT("Four different characters are used"), Used.Num(), 4);

		// The board camera keeps its angle when the pawn turns onto a new tile, like a board game.
		{
			ACharacter* Pawn = Cast<ACharacter>(Players[1]->GetPawn());
			Pawn->DispatchBeginPlay();
			USpringArmComponent* CameraArm = Pawn->FindComponentByClass<USpringArmComponent>();
			const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>();
			if (TestNotNull(TEXT("Board pawn has a camera arm"), CameraArm) && TestNotNull(TEXT("Board pawn has a camera"), Camera))
			{
				const FVector StartView = Camera->GetForwardVector().GetSafeNormal2D();
				Pawn->SetActorRotation(FRotator(0.0f, 90.0f, 0.0f));
				CameraArm->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
				TestTrue(TEXT("Board camera does not swing round when the pawn turns"),
					Camera->GetForwardVector().GetSafeNormal2D().Equals(StartView, 0.001f));
			}
		}

		// A minigame gives the player another pawn; it shows the same character, and so does the board pawn afterwards.
		AChaosCarnivalPlayerController* PC = Players[0];
		const FPlayerCharacterOption& Character =
			Characters[PC->GetPlayerState<AChaosCarnivalPlayerState>()->GetCharacterIndex()];
		ACharacter* BoardPawn = Cast<ACharacter>(PC->GetPawn());
		ACharacter* MinigamePawn = World->SpawnActor<ACharacter>(PlayerClass, FVector(0, 500.f, 0), FRotator::ZeroRotator, Spawn);
		PC->Possess(MinigamePawn);
		TestEqual(TEXT("Minigame pawn shows the character's model"),
			MinigamePawn->GetMesh()->GetSkeletalMeshAsset(), Character.Mesh.Get());
		UAnimSingleNodeInstance* Playing = MinigamePawn->GetMesh()->GetSingleNodeInstance();
		if (TestNotNull(TEXT("Minigame pawn plays an animation"), Playing))
		{
			TestEqual(TEXT("Standing minigame pawn loops the character's idle"), Playing->GetCurrentAsset(),
				static_cast<UAnimationAsset*>(Character.IdleAnimation.Get()));
			TestTrue(TEXT("Minigame idle loops"), Playing->IsLooping());
		}
		UPlayerCharacterAnimComponent* MinigameAnimation = MinigamePawn->FindComponentByClass<UPlayerCharacterAnimComponent>();
		if (TestNotNull(TEXT("Minigame pawn gets character animation"), MinigameAnimation))
		{
			MinigamePawn->GetCharacterMovement()->Velocity = FVector(100.0f, 0.0f, 0.0f);
			MinigameAnimation->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
			Playing = MinigamePawn->GetMesh()->GetSingleNodeInstance();
			if (TestNotNull(TEXT("Moving minigame pawn plays an animation"), Playing))
			{
				TestEqual(TEXT("Slow minigame pawn walks"), Playing->GetCurrentAsset(),
					static_cast<UAnimationAsset*>(Character.MovingAnimation.Get()));
				TestTrue(TEXT("Minigame pawn walks faster than the walk is made for"), Playing->GetPlayRate() > 1.0f);
			}
			MinigamePawn->GetCharacterMovement()->Velocity = FVector(500.0f, 0.0f, 0.0f);
			MinigameAnimation->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
			Playing = MinigamePawn->GetMesh()->GetSingleNodeInstance();
			if (TestNotNull(TEXT("Fast minigame pawn plays an animation"), Playing))
			{
				TestEqual(TEXT("Fast minigame pawn runs"), Playing->GetCurrentAsset(),
					static_cast<UAnimationAsset*>(Character.RunAnimation.Get()));
				TestTrue(TEXT("Minigame pawn runs faster than the run is made for"), Playing->GetPlayRate() > 1.0f);
				TestTrue(TEXT("Minigame run loops"), Playing->IsLooping());
			}
			MinigameAnimation->PlayPush();
			MinigameAnimation->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
			Playing = MinigamePawn->GetMesh()->GetSingleNodeInstance();
			if (TestNotNull(TEXT("Pushing minigame pawn plays an animation"), Playing))
			{
				TestEqual(TEXT("Push plays even while running"), Playing->GetCurrentAsset(),
					static_cast<UAnimationAsset*>(Character.PushAnimation.Get()));
				TestFalse(TEXT("Push plays once"), Playing->IsLooping());
			}
			MinigameAnimation->TickComponent(Character.PushAnimation.Get()->GetPlayLength(), LEVELTICK_All, nullptr);
			Playing = MinigamePawn->GetMesh()->GetSingleNodeInstance();
			if (TestNotNull(TEXT("Minigame pawn plays an animation after the push"), Playing))
			{
				TestEqual(TEXT("Minigame pawn runs again after the push"), Playing->GetCurrentAsset(),
					static_cast<UAnimationAsset*>(Character.RunAnimation.Get()));
			}
			MinigamePawn->GetCharacterMovement()->Velocity = FVector::ZeroVector;
			MinigameAnimation->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
			TestEqual(TEXT("Minigame pawn returns to idle when it stops"), Playing->GetCurrentAsset(),
				static_cast<UAnimationAsset*>(Character.IdleAnimation.Get()));
		}
		PC->Possess(BoardPawn);
		TestEqual(TEXT("Board pawn keeps the character after the minigame"),
			BoardPawn->GetMesh()->GetSkeletalMeshAsset(), Character.Mesh.Get());

		World->DestroyWorld(false);
	}

	// A pawn that starts facing another way than the arm's default keeps that board angle after it moves, the way
	// pawns start on MP_Island's PlayerStarts.
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		World->InitializeActorsForPlay(FURL());
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACharacter* Pawn = World->SpawnActor<ACharacter>(PlayerClass, FVector::ZeroVector, FRotator(0.0f, -135.0f, 0.0f), Spawn);
		NewObject<UBoardPawnMovementComponent>(Pawn)->RegisterComponent();
		Pawn->DispatchBeginPlay();
		Pawn->SetActorLocation(FVector(300.0f, 0.0f, 0.0f));
		if (const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>())
		{
			TestTrue(TEXT("Board camera keeps the pawn's starting angle after the pawn moves"),
				Camera->GetForwardVector().GetSafeNormal2D().Equals(FRotator(0.0f, -135.0f, 0.0f).Vector(), 0.001f));
		}
		World->DestroyWorld(false);
	}
	return true;
}

#endif
