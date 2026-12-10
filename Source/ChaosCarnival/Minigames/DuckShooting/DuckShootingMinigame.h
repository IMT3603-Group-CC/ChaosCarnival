#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "DuckShootingMinigame.generated.h"

class AChaosCarnivalPlayerState;
class ADuckTarget;

/**
 * Carnival shooting gallery: players shoot ducks moving back and forth, and the most points wins.
 *
 * Every player controls an ADuckShooter at one of the spawn points and shoots the same ducks (ADuckTarget)
 * placed in the level. A hit gives the player the duck's points, and the duck disappears for a moment.
 * Shots only count from GO, after the minigame's countdown (Start Countdown Time), and the time limit starts at GO.
 */
UCLASS()
class CHAOSCARNIVAL_API ADuckShootingMinigame : public AMinigameBase
{
	GENERATED_BODY()

public:
	ADuckShootingMinigame();

	/**
	 * Server only: gives the player the duck's points and knocks the duck down, if it is still standing.
	 *
	 * @param Player The player who shot
	 * @param Duck The duck they hit
	 * @return true if the hit counted; false if the minigame isn't running, the player isn't in it, or the duck is already down
	 */
	bool RegisterHit(AChaosCarnivalPlayerState* Player, ADuckTarget* Duck);
	
	/**
	* Server only: takes MissPenalty points from a player who missed MissesBeforePenalty shots in a row.
	*
	* @param Player The player who missed
	* @return true if the points were taken; false if the minigame isn't running or the player isn't in it
	*/
	bool RegisterMissPenalty(AChaosCarnivalPlayerState* Player);

	/** Gets how many misses in a row cost a player points. */
	int32 GetMissesBeforePenalty() const { return MissesBeforePenalty; }

	/** Gets how many points a player loses for missing too many shots in a row. */
	int32 GetMissPenalty() const { return MissPenalty; }

protected:
	/** Starts the barker's countdown on every player's machine, so its "GO!" comes when shots start to count. */
	virtual void OnMinigameCountdownStarted_Implementation(float Seconds) override;

	/** Runs at GO: connects each player's pawn to the minigame, so their hits count and their clock starts. */
	virtual void OnMinigameStarted_Implementation() override;
	
	/** How many misses in a row cost a player points. */
	UPROPERTY(EditAnywhere, Category = "Duck Shooting", meta = (ClampMin = "1"))
	int32 MissesBeforePenalty = 3;

	/** Points a player loses for missing MissesBeforePenalty shots in a row. */
	UPROPERTY(EditAnywhere, Category = "Duck Shooting", meta = (ClampMin = "0"))
	int32 MissPenalty = 1;
};
