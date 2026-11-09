#include "MinigameManager.h"

#include "Minigames/MinigameBase.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Results/MatchWinnerLibrary.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

AMinigameManager::AMinigameManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

/**
 * Picks a random minigame and starts loading its level.
 * @return True if a minigame is loading
 */
bool AMinigameManager::StartRandomMinigame()
{
	// Only the server moves players around.
	if (!HasAuthority())
	{
		return false;
	}

	if (IsPlayingMinigame())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: A minigame is already running.")
		);

		return false;
	}

	if (UMatchWinnerLibrary::GetPlayersInMatch(this).IsEmpty())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: No players. Is the level using the Chaos Carnival GameMode?")
		);

		return false;
	}

	// Pick a random minigame, skipping empty entries in the list.
	TArray<TSoftObjectPtr<UWorld>> Levels = MinigameLevels;
	Levels.RemoveAll([](const TSoftObjectPtr<UWorld>& Level) { return Level.IsNull(); });

	if (Levels.IsEmpty())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: No minigame levels are set on the MinigameManager.")
		);

		return false;
	}

	const TSoftObjectPtr<UWorld>& Level = Levels[FMath::RandRange(0, Levels.Num() - 1)];

	// Load the minigame into the board world, far away from the board.
	bool bLoading = false;
	MinigameLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		this,
		Level,
		MinigameLocation,
		FRotator::ZeroRotator,
		bLoading
	);

	if (!bLoading || !MinigameLevel)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Minigame start failed: Could not load %s."),
			*Level.ToString()
		);

		MinigameLevel = nullptr;
		return false;
	}

	MinigameLevel->OnLevelShown.AddDynamic(this, &AMinigameManager::HandleMinigameLevelShown);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Loading minigame %s."),
		*Level.GetAssetName()
	);

	return true;
}

/**
 * Called when the minigame level has loaded. Moves the players into it and starts the minigame.
 */
void AMinigameManager::HandleMinigameLevelShown()
{
	CurrentMinigame = FindMinigameInLevel();
	if (!CurrentMinigame)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Minigame start failed: The minigame level has no minigame actor (a subclass of MinigameBase).")
		);

		UnloadMinigameLevel();
		return;
	}

	const TArray<AChaosCarnivalPlayerState*> Players = MovePlayersIntoMinigame(
		UMatchWinnerLibrary::GetPlayersInMatch(this)
	);

	if (Players.IsEmpty())
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Minigame start failed: No players could be moved into %s."),
			*CurrentMinigame->GetMinigameName().ToString()
		);

		UnloadMinigameLevel();
		return;
	}

	CurrentMinigame->StartMinigame(Players);
	OnMinigameStarted.Broadcast(CurrentMinigame);
}

/**
 * Gives each player a minigame pawn at their spawn point and has them control it.
 * @param Players The players to move
 * @return The players that were moved
 */
TArray<AChaosCarnivalPlayerState*> AMinigameManager::MovePlayersIntoMinigame(const TArray<AChaosCarnivalPlayerState*>& Players)
{
	TArray<AChaosCarnivalPlayerState*> MovedPlayers;

	UWorld* World = GetWorld();
	AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	if (!World || !CurrentMinigame)
	{
		return MovedPlayers;
	}

	for (AChaosCarnivalPlayerState* Player : Players)
	{
		APlayerController* Controller = Player->GetPlayerController();
		if (!Controller)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s has no controller and stays on the board."),
				*Player->GetPlayerName()
			);

			continue;
		}

		// Use the minigame's pawn, or the GameMode's default pawn if it has none.
		TSubclassOf<APawn> PawnClass = CurrentMinigame->GetPawnClass();
		if (!PawnClass && GameMode)
		{
			PawnClass = GameMode->GetDefaultPawnClassForController(Controller);
		}

		if (!PawnClass)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("No pawn class for %s in the minigame."),
				*Player->GetPlayerName()
			);

			continue;
		}

		// Spawn the pawn in the minigame level, so it belongs to the minigame.
		FActorSpawnParameters SpawnParams;
		SpawnParams.OverrideLevel = MinigameLevel->GetLoadedLevel();
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

		APawn* Pawn = World->SpawnActor<APawn>(
			PawnClass,
			CurrentMinigame->GetSpawnTransform(MovedPlayers.Num()),
			SpawnParams
		);

		if (!Pawn)
		{
			continue;
		}

		MinigamePawns.Add(Pawn);
		Controller->Possess(Pawn);
		MovedPlayers.Add(Player);
	}

	return MovedPlayers;
}

/**
 * @return The first minigame actor in the loaded minigame level, or nullptr if there is none
 */
AMinigameBase* AMinigameManager::FindMinigameInLevel() const
{
	const ULevel* Level = MinigameLevel ? MinigameLevel->GetLoadedLevel() : nullptr;
	if (!Level)
	{
		return nullptr;
	}

	for (AActor* Actor : Level->Actors)
	{
		if (AMinigameBase* Minigame = Cast<AMinigameBase>(Actor))
		{
			return Minigame;
		}
	}

	return nullptr;
}

/**
 * Unloads the minigame level and everything in it.
 */
void AMinigameManager::UnloadMinigameLevel()
{
	if (MinigameLevel)
	{
		MinigameLevel->OnLevelShown.RemoveAll(this);
		MinigameLevel->SetIsRequestingUnloadAndRemoval(true);
	}

	MinigameLevel = nullptr;
	CurrentMinigame = nullptr;
	MinigamePawns.Reset();
}
