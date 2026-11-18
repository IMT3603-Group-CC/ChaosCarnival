#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Core/ChaosCarnivalGameModeBase.h"
#include "TurnSystem/TurnManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardPlayerCountTest,
	"ChaosCarnival.Board.SelectedPlayerCountAndIdle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoardPlayerCountTest::RunTest(const FString& Parameters)
{
	for (int32 Count = 1; Count <= 4; ++Count)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		ATurnManager* Manager = World->SpawnActor<ATurnManager>();
		Manager->PlayerCount = Count;
		AChaosCarnivalGameModeBase* Mode = World->SpawnActor<AChaosCarnivalGameModeBase>();
		for (int32 Index = 0; Index < 4; ++Index)
		{
			auto* PC = World->SpawnActor<AChaosCarnivalPlayerController>();
			APawn* Pawn = Mode->SpawnDefaultPawnAtTransform(PC,
				FTransform(FVector(Index * 300.f, 0, 100.f)));
			if (Index >= Count)
			{
				TestNull(TEXT("Unused player slots do not spawn characters"), Pawn);
				continue;
			}
			if (!TestNotNull(TEXT("Selected player has a character"), Pawn)) continue;
			PC->Possess(Pawn);
			auto* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
			auto* Mesh = Pawn->FindComponentByClass<USkeletalMeshComponent>();
			if (TestNotNull(TEXT("Every player gets board animations at spawn"), Movement) &&
				TestNotNull(TEXT("Player mesh exists"), Mesh) &&
				TestNotNull(TEXT("Idle is initialized before board registration"), Mesh->GetSingleNodeInstance()))
			{
				TestEqual(TEXT("Every selected player plays idle"), Mesh->GetSingleNodeInstance()->GetCurrentAsset(),
					static_cast<UAnimationAsset*>(Movement->IdleAnimation));
				TestTrue(TEXT("Every player's idle loops"), Mesh->GetSingleNodeInstance()->IsLooping());
			}
		}
		int32 PawnCount = 0;
		for (TActorIterator<APawn> It(World); It; ++It) ++PawnCount;
		TestEqual(TEXT("Only the selected number of characters exists"), PawnCount, Count);
		World->DestroyWorld(false);
	}
	return true;
}

#endif
