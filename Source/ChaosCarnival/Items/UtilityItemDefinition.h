// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"
#include "UtilityItemDefinition.generated.h"

UENUM(BlueprintType)
enum class EUtilityEffect : uint8
{
	/** Move: adds Magnitude extra steps to the player's movement this turn. */
	ExtraSteps,
	/** Defend: blocks the next Magnitude hits from weapons or traps. */
	Shield,
	/** Advantage: lets the player spin the movement reel Magnitude more times and keep the result they want. */
	Reroll
};

UCLASS(BlueprintType)
class CHAOSCARNIVAL_API UUtilityItemDefinition : public UItemDefinition
{
	GENERATED_BODY()

public:
	UUtilityItemDefinition();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Utility")
	EUtilityEffect Effect = EUtilityEffect::ExtraSteps;

	/** Strength of the effect. What it counts depends on Effect: steps, blocked hits or extra spins. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Utility", meta = (ClampMin = 1))
	int32 Magnitude = 1;
};
