#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ChaosCarnivalGameModeBase.generated.h"

UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	AChaosCarnivalGameModeBase();

	virtual void HandleStartingNewPlayer_Implementation(
		APlayerController* NewPlayer
	) override;
};