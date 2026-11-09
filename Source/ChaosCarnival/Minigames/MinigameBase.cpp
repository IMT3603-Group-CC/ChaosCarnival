#include "MinigameBase.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Pawn.h"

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
	for (AChaosCarnivalPlayerState* Player : InPlayers)
	{
		if (Player)
		{
			Players.Add(Player);
		}
	}

	bIsRunning = true;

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
