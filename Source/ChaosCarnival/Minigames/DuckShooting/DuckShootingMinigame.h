#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "DuckShootingMinigame.generated.h"

/**
 * Carnival shooting gallery: players shoot ducks moving back and forth, and the most points wins.
 */
UCLASS()
class CHAOSCARNIVAL_API ADuckShootingMinigame : public AMinigameBase
{
	GENERATED_BODY()

public:
	ADuckShootingMinigame();
};
