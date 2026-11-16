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

protected:
	/** Connects each player's pawn to the minigame, so their hits count. */
	virtual void OnMinigameStarted_Implementation() override;
};
