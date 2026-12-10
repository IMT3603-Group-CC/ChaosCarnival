#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "HighStrikerMinigame.generated.h"

class AChaosCarnivalPlayerState;
class AHighStrikerPawn;
class ACameraActor;

/**
 * Fired on the server when the countdown starts. The countdown clock Blueprint listens for it.
 *
 * @param Seconds How long until GO
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHighStrikerCountdownStarted, float, Seconds);

/**
 * High Striker: players mash a button to send a ball up their tower, and the first to reach the target wins.
 *
 * Every player gets their own tower, and everyone sees every ball climb as its player presses.
 * When someone reaches TargetPresses, the presses lock and that player's bell rings. If MashTime runs out first,
 * the presses lock without a bell. Either way the balls stay where they are and the minigame finishes after FinishDelay.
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
	 * Server only: counts a press from a player. When they reach the target, rings their bell and ends the mashing.
	 *
	 * @param Pawn The pawn of the player who pressed
	 */
	void RegisterPress(AHighStrikerPawn* Pawn);

	/**
	 * Server only: lines up the towers of every player in the match and points them at the shared camera, before the
	 * minigame starts. Called each time a player takes control of their tower. Does nothing once the minigame runs.
	 */
	void PlaceTowersBeforeStart();
	
	/** Fired on the server when the countdown starts. The countdown clock Blueprint binds to this. */
	UPROPERTY(BlueprintAssignable, Category = "High Striker")
	FHighStrikerCountdownStarted OnCountdownStarted;

protected:
	/** Starts the minigame on its own when the level is opened without a MinigameManager, for testing. */
	virtual void BeginPlay() override;

	/** Stops the standalone start timer when the level is unloaded. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Lines up the towers of the players who are in, for the last time, and connects each pawn to the minigame. */
	virtual void OnMinigameStarted_Implementation() override;

	/** Cleans up the minigame when it is over. */
	virtual void OnMinigameFinished_Implementation() override;

	/** How many presses it takes to win. */
	UPROPERTY(EditAnywhere, Category = "High Striker", meta = (ClampMin = "1"))
	int32 TargetPresses = 100;
	
	/** Space between the towers. The towers stand in a row, centered on this actor. */
	UPROPERTY(EditAnywhere, Category = "High Striker", meta = (ClampMin = "0", Units = "cm"))
	float TowerSpacing = 300.f;

	/**
	 * The camera every player looks through, one per player count:
	 * the first entry frames 1 tower, the second 2 towers, and so on.
	 */
	UPROPERTY(EditInstanceOnly, Category = "High Striker")
	TArray<TObjectPtr<ACameraActor>> Cameras;
	
	/** How long players can mash before the presses lock without a bell. 0 means only reaching the target ends it. */
	UPROPERTY(EditAnywhere, Category = "High Striker", meta = (ClampMin = "0", Units = "s"))
	float MashTime = 30.f;
	
	/** How long the 3, 2, 1 countdown lasts before presses count. 0 skips it. */
	UPROPERTY(EditAnywhere, Category = "High Striker", meta = (ClampMin = "0", Units = "s"))
	float CountdownTime = 3.f;

	/**
	 * How long to wait after the presses lock before the minigame finishes,
	 * so everyone sees how high every ball got and the bell wobble.
	 */
	UPROPERTY(EditAnywhere, Category = "High Striker", meta = (ClampMin = "0", Units = "s"))
	float FinishDelay = 3.f;

	/** Seconds to wait before starting when the level is opened on its own, so the players have time to join. */
	UPROPERTY(EditAnywhere, Category = "High Striker|Testing", meta = (ClampMin = "0", Units = "s"))
	float StandaloneStartDelay = 2.f;

private:
	/** Starts the minigame with every player in the match. Only used when testing the level on its own. */
	void StartWithEveryone();
	
	/**
	 * Gets where a tower stands in the row.
	 *
	 * @param Index The tower's position in the row, from 0
	 * @param Count How many towers there are
	 */
	FTransform GetTowerTransform(int32 Index, int32 Count) const;

	/**
	 * Gets the camera for this many players.
	 *
	 * @param Count How many players there are
	 * @return The camera, or nothing if none is set for that many players
	 */
	ACameraActor* GetCameraForPlayerCount(int32 Count) const;

	/**
	 * Server only: moves each player's tower to its spot in the row and points every tower at the camera for that many
	 * players.
	 *
	 * @param TowerPlayers The players in row order. A player who doesn't control a tower yet keeps their spot free.
	 */
	void PlaceTowers(const TArray<AChaosCarnivalPlayerState*>& TowerPlayers);

	/** Server only: locks the presses, logs how far everyone got and finishes the minigame after FinishDelay. */
	void EndMash();

	/** True once the mashing is over. Presses no longer count after that. */
	bool bMashOver = false;
	
	/** Server only: ends the countdown. Presses count from now on, and MashTime starts. */
	void StartMash();

	/** True once the countdown is over. Presses before that don't count. */
	bool bMashStarted = false;

	FTimerHandle CountdownTimer;

	FTimerHandle MashTimer;
	FTimerHandle FinishTimer;

	FTimerHandle StandaloneStartTimer;
};