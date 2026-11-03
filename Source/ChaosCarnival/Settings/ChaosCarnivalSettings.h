#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ChaosCarnivalSettings.generated.h"

/**
 * @brief Game balance values, editable in Project Settings > Game > Chaos Carnival.
 * Saved to DefaultGame.ini so the whole team shares them.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Chaos Carnival"))
class CHAOSCARNIVAL_API UChaosCarnivalSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UChaosCarnivalSettings();

	/** @brief Health every player starts a match with. */
	UPROPERTY(Config, EditAnywhere, Category="Health", meta=(ClampMin="1"))
	int32 MaxHealth = 100;
};