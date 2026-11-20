#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "HighStrikerMinigame.generated.h"

class AHighStrikerPawn;

/**
 * High Striker: players mash a button to send a ball up their tower, and the first to reach the target wins.
 *
 * Every player gets their own tower. Each press moves the ball one step up. When someone reaches
 * TargetPresses, every ball launches to its player's progress and the minigame finishes.
 */
UCLASS()
class CHAOSCARNIVAL_API AHighStrikerMinigame : public AMinigameBase
{
	GENERATED_BODY()

public:
	AHighStrikerMinigame();

	/** Gets how many presses it takes to win. */
	UFUNCTION(BlueprintPure, Category = "High Striker")
	int32 GetTargetPresses() const { return TargetPresses; }

	/**
	 * Server only: counts a press from a player, and finishes the minigame when they reach the target.
	 *
	 * @param Pawn The pawn of the player who pressed
	 */
	void RegisterPress(AHighStrikerPawn* Pawn);

protected:
	/** Starts the minigame on its own when the level is opened without a MinigameManager, for testing. */
	virtual void BeginPlay() override;

	/** Stops the standalone start timer when the level is unloaded. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Connects each player's pawn to the minigame once the players are in. */
	virtual void OnMinigameStarted_Implementation() override;

	/** Cleans up the minigame when it is over. */
	virtual void OnMinigameFinished_Implementation() override;

	/** How many presses it takes to win. */
	UPROPERTY(EditAnywhere, Category = "High Striker", meta = (ClampMin = "1"))
	int32 TargetPresses = 100;

	/** Seconds to wait before starting when the level is opened on its own, so the players have time to join. */
	UPROPERTY(EditAnywhere, Category = "High Striker|Testing", meta = (ClampMin = "0", Units = "s"))
	float StandaloneStartDelay = 2.f;

private:
	/** Starts the minigame with every player in the match. Only used when testing the level on its own. */
	void StartWithEveryone();

	FTimerHandle StandaloneStartTimer;
};