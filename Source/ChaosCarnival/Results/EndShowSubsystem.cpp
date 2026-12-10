#include "EndShowSubsystem.h"

#include "Audio/GameSounds.h"
#include "Results/MatchWinnerLibrary.h"
#include "Components/TimelineComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"

#include "Core/ChaosCarnivalGameState.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "UI/ChaosCarnivalHUD.h"
#include "Camera/CameraActor.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	// Far away from the board, and from where the minigames load (AMinigameManager::MinigameLocation).
	const FVector ShowLocation(-200000.f, 0.f, 0.f);

	// Seconds the camera takes to move from the board to the show.
	constexpr float CameraBlendTime = 0.f;

	// The show's human cannonball. Its Flight timeline plays while it flies.
	const TCHAR* CannonballClassPath = TEXT("/Game/Results/CannonShow/BP_HumanCannonball.BP_HumanCannonball_C");

	// How often the cannonballs are checked, in seconds.
	constexpr float CannonballCheckInterval = 0.05f;

	// The winner is named this long after the last landing, even if not every player was fired.
	constexpr double WinnerAfterQuietSeconds = 6.0;

	// Seconds after the last landing before the barker names the winner.
	constexpr float WinnerDelay = 1.0f;
}

void UEndShowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UWorld* World = GetWorld();
	GameStateSetHandle = World->GameStateSetEvent.AddUObject(this, &UEndShowSubsystem::HandleGameStateSet);

	if (AGameStateBase* GameState = World->GetGameState())
	{
		HandleGameStateSet(GameState);
	}
}

void UEndShowSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.Remove(GameStateSetHandle);

		if (AChaosCarnivalGameState* GameState = World->GetGameState<AChaosCarnivalGameState>())
		{
			GameState->OnTurnStateChanged.RemoveAll(this);
		}
	}

	if (ShowLevel)
	{
		ShowLevel->OnLevelShown.RemoveAll(this);
		ShowLevel = nullptr;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CannonballTimer);
	}

	Super::Deinitialize();
}

bool UEndShowSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

/**
 * Listens for the end of the match. Only the board's GameState has turns, so other levels never get the show.
 * @param GameState The world's new GameState
 */
void UEndShowSubsystem::HandleGameStateSet(AGameStateBase* GameState)
{
	AChaosCarnivalGameState* CarnivalGameState = Cast<AChaosCarnivalGameState>(GameState);
	if (!CarnivalGameState)
	{
		return;
	}

	CarnivalGameState->OnTurnStateChanged.AddUniqueDynamic(this, &UEndShowSubsystem::HandleTurnStateChanged);

	// A player who joins after the match ended still gets the show.
	if (CarnivalGameState->GetTurnPhase() == ETurnPhase::GameOver)
	{
		StartEndShow();
	}
}

void UEndShowSubsystem::HandleTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	if (Phase == ETurnPhase::GameOver)
	{
		StartEndShow();
	}
}

/**
 * Loads the End Show Level into this machine's world. The cameras switch once it is in.
 */
void UEndShowSubsystem::StartEndShow()
{
	if (bStarted)
	{
		return;
	}

	const TSoftObjectPtr<UWorld>& Level = GetDefault<UChaosCarnivalSettings>()->EndShowLevel;
	if (Level.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("End show: no End Show Level is set in Project Settings > Chaos Carnival."));
		return;
	}

	bStarted = true;

	bool bLoading = false;
	ShowLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		this,
		Level,
		ShowLocation,
		FRotator::ZeroRotator,
		bLoading,
		TEXT("EndShow")
	);

	if (!bLoading || !ShowLevel)
	{
		UE_LOG(LogTemp, Error, TEXT("End show: could not load %s."), *Level.ToString());
		ShowLevel = nullptr;
		return;
	}

	ShowLevel->OnLevelShown.AddDynamic(this, &UEndShowSubsystem::HandleShowLevelShown);

	UE_LOG(LogTemp, Warning, TEXT("End show: loading %s."), *Level.GetAssetName());
}

/**
 * Points every local player's camera at the show's first Camera Actor and takes the board HUD off their screen.
 */
void UEndShowSubsystem::HandleShowLevelShown()
{
	ULevel* Level = ShowLevel ? ShowLevel->GetLoadedLevel() : nullptr;

	ACameraActor* Camera = nullptr;
	if (Level)
	{
		for (AActor* Actor : Level->Actors)
		{
			Camera = Cast<ACameraActor>(Actor);
			if (Camera)
			{
				break;
			}
		}
	}

	if (!Camera)
	{
		UE_LOG(LogTemp, Warning, TEXT("End show: the End Show Level has no Camera Actor, so the view stays on the board."));
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PlayerController = It->Get();
		if (!PlayerController || !PlayerController->IsLocalController())
		{
			continue;
		}

		if (Camera)
		{
			PlayerController->SetViewTargetWithBlend(Camera, CameraBlendTime);
		}

		if (AChaosCarnivalHUD* HUD = PlayerController->GetHUD<AChaosCarnivalHUD>())
		{
			HUD->HideBoardHud();
		}
	}

	CannonballClass = TSoftClassPtr<AActor>(FSoftObjectPath(CannonballClassPath)).LoadSynchronous();
	ExpectedLandings = UMatchWinnerLibrary::GetPlayersInMatch(this).Num();
	if (CannonballClass && GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		GetWorld()->GetTimerManager().SetTimer(
			CannonballTimer, this, &UEndShowSubsystem::WatchCannonballs, CannonballCheckInterval, true);
	}
}

void UEndShowSubsystem::WatchCannonballs()
{
	UWorld* World = GetWorld();
	const UGameSounds& Sounds = UGameSounds::Get();
	for (TActorIterator<AActor> It(World, CannonballClass); It; ++It)
	{
		const UTimelineComponent* Flight = It->FindComponentByClass<UTimelineComponent>();
		if (!Flight)
		{
			continue;
		}
		const bool bFlying = Flight->IsPlaying();
		bool& bWasFlying = CannonballFlying.FindOrAdd(*It, false);
		if (bFlying && !bWasFlying)
		{
			UGameSounds::Play(this, Sounds.CannonShot);
		}
		else if (!bFlying && bWasFlying)
		{
			UGameSounds::Play(this, Sounds.CannonLanding);
			UGameSounds::Play(this, Sounds.Cheer);
			++Landings;
			LastLandingTime = World->GetTimeSeconds();
		}
		bWasFlying = bFlying;
	}

	// Everyone has landed: the barker names the winner, to applause.
	const bool bAllLanded = Landings > 0 && Landings >= ExpectedLandings;
	if (bAllLanded || (Landings > 0 && World->GetTimeSeconds() - LastLandingTime > WinnerAfterQuietSeconds))
	{
		World->GetTimerManager().ClearTimer(CannonballTimer);
		UGameSounds::Play(this, Sounds.Winner, WinnerDelay);
		UGameSounds::Play(this, Sounds.Applause, WinnerDelay + 0.3f);
	}
}
