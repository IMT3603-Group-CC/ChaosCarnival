#include "MinigameBase.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

namespace
{
	// Space between players when the minigame has fewer spawn points than players.
	constexpr float FallbackSpawnSpacing = 200.f;
}

AMinigameBase::AMinigameBase()
{
	PrimaryActorTick.bCanEverTick = false;

	// Gives the minigame a location for its spawn points.
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

/**
 * Starts the minigame with the given players.
 * @param InPlayers The players taking part
 */
void AMinigameBase::StartMinigame(const TArray<AChaosCarnivalPlayerState*>& InPlayers)
{
	if (bIsRunning)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: %s is already running."),
			*MinigameName.ToString()
		);

		return;
	}

	Players.Reset();
	FinishedPlayers.Reset();
	for (AChaosCarnivalPlayerState* Player : InPlayers)
	{
		if (Player)
		{
			Players.Add(Player);
		}
	}

	bIsRunning = true;

	if (TimeLimit > 0.f)
	{
		GetWorldTimerManager().SetTimer(TimeLimitTimer, this, &AMinigameBase::FinishMinigame, TimeLimit, false);
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Minigame %s started with %d players."),
		*MinigameName.ToString(),
		Players.Num()
	);

	OnMinigameStarted();
}

/**
 * Ends the minigame and tells the listeners. Does nothing if it is not running.
 */
void AMinigameBase::FinishMinigame()
{
	if (!bIsRunning)
	{
		return;
	}

	bIsRunning = false;
	GetWorldTimerManager().ClearTimer(TimeLimitTimer);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Minigame %s finished."),
		*MinigameName.ToString()
	);

	OnMinigameFinished();
	OnFinished.Broadcast(this);
}

/**
 * Marks a player as done. Finishes the minigame once every player is done.
 * @param Player The player who is done
 */
void AMinigameBase::MarkPlayerFinished(AChaosCarnivalPlayerState* Player)
{
	if (!bIsRunning || !Players.Contains(Player) || FinishedPlayers.Contains(Player))
	{
		return;
	}

	FinishedPlayers.Add(Player);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%s finished the minigame (%d/%d)."),
		*Player->GetPlayerName(),
		FinishedPlayers.Num(),
		Players.Num()
	);

	if (FinishedPlayers.Num() >= Players.Num())
	{
		FinishMinigame();
	}
}

/**
 * @param Player Player to check
 * @return True if the player has been marked as done
 */
bool AMinigameBase::HasPlayerFinished(const AChaosCarnivalPlayerState* Player) const
{
	return FinishedPlayers.Contains(Player);
}

/**
 * @return The seconds left before the time limit runs out, or 0 if there is none
 */
float AMinigameBase::GetTimeRemaining() const
{
	if (!bIsRunning || !GetWorldTimerManager().IsTimerActive(TimeLimitTimer))
	{
		return 0.f;
	}

	return GetWorldTimerManager().GetTimerRemaining(TimeLimitTimer);
}

/**
 * @return The players taking part in the minigame
 */
TArray<AChaosCarnivalPlayerState*> AMinigameBase::GetPlayers() const
{
	return TArray<AChaosCarnivalPlayerState*>(Players);
}

/**
 * Gets where a player starts in the minigame.
 * @param PlayerIndex The player's position in the player list
 * @return The spawn point in world space
 */
FTransform AMinigameBase::GetSpawnTransform(int32 PlayerIndex) const
{
	if (SpawnPoints.IsValidIndex(PlayerIndex))
	{
		// Spawn points are relative to the minigame actor.
		return SpawnPoints[PlayerIndex] * GetActorTransform();
	}

	// Not enough spawn points: line players up next to the minigame so they don't spawn on top of each other.
	FTransform Fallback = GetActorTransform();
	Fallback.AddToTranslation(GetActorRightVector() * FallbackSpawnSpacing * PlayerIndex);
	return Fallback;
}

/**
 * Called when the minigame starts. Empty here, subclasses set up their minigame.
 */
void AMinigameBase::OnMinigameStarted_Implementation()
{
}

/**
 * Called when the minigame finishes. Empty here, subclasses clean up their minigame.
 */
void AMinigameBase::OnMinigameFinished_Implementation()
{
}

void AMinigameBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(TimeLimitTimer);
	Super::EndPlay(EndPlayReason);
}
