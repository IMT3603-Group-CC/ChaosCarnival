#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MinigameManager.generated.h"

class AChaosCarnivalPlayerState;
class AMinigameBase;
class APawn;
class ULevelStreamingDynamic;
class UWorld;

/**
 * Delegate fired when the players have been moved into a minigame and it has started.
 *
 * @param Minigame The minigame that started
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FMinigameStarted,
	AMinigameBase*,
	Minigame
);

/**
 * Moves players from the board into a minigame.
 *
 * Put it in the board level and select it in the TurnManager's MinigameManager setting.
 * Each minigame is its own level with an AMinigameBase actor in it. The level is loaded into
 * the board world far away from the board, so the board and the match state stay loaded.
 */
UCLASS()
class CHAOSCARNIVAL_API AMinigameManager : public AActor
{
	GENERATED_BODY()

public:
	AMinigameManager();

	/**
	 * Picks a random minigame and starts loading its level. The players are moved into it once it has loaded.
	 *
	 * @return true if a minigame is loading; false if there are no minigame levels, one is already running, or there are no players
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	bool StartRandomMinigame();

	/** True from the moment a minigame starts loading. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	bool IsPlayingMinigame() const { return MinigameLevel != nullptr; }

	/** Gets the minigame being played, or nullptr while none is running or it is still loading. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	AMinigameBase* GetCurrentMinigame() const { return CurrentMinigame; }

	/** Fired when the players have been moved into a minigame and it has started. */
	UPROPERTY(BlueprintAssignable, Category = "Minigame")
	FMinigameStarted OnMinigameStarted;

private:
	/** The minigames to pick from. Each level needs one minigame actor (a subclass of MinigameBase). */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	TArray<TSoftObjectPtr<UWorld>> MinigameLevels;

	/** Where minigame levels are loaded. Keep it far away from the board. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	FVector MinigameLocation = FVector(200000.f, 0.f, 0.f);

	/** Called when the minigame level has loaded and is visible. */
	UFUNCTION()
	void HandleMinigameLevelShown();

	/** Gives each player a minigame pawn at their spawn point and has them control it. */
	TArray<AChaosCarnivalPlayerState*> MovePlayersIntoMinigame(const TArray<AChaosCarnivalPlayerState*>& Players);

	/** Finds the minigame actor in the loaded minigame level. */
	AMinigameBase* FindMinigameInLevel() const;

	void UnloadMinigameLevel();

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> MinigameLevel;

	UPROPERTY(Transient)
	TObjectPtr<AMinigameBase> CurrentMinigame;

	/** The pawns players control in the minigame. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> MinigamePawns;
};
