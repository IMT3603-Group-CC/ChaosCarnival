#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "TestMinigame.generated.h"

/**
 * Test minigame that gives every player a random score when it starts, to try out minigame results and rewards.
 *
 * Place it in a minigame level instead of a real minigame. Delete when real minigames exist.
 */
UCLASS()
class CHAOSCARNIVAL_API ATestMinigame : public AMinigameBase
{
	GENERATED_BODY()

protected:
	virtual void OnMinigameStarted_Implementation() override;
};
