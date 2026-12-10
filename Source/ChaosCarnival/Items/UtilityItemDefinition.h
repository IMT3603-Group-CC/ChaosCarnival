// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"
#include "UtilityItemDefinition.generated.h"

class UHealthComponent;

UENUM(BlueprintType)
enum class EUtilityEffect : uint8
{
	/** Move: adds Magnitude extra steps to the player's movement this turn. */
	ExtraSteps,
	/** Defend: blocks the next Magnitude hits from weapons or traps. */
	Shield,
	/** Advantage: lets the player spin the movement reel Magnitude more times and keep the result they want. */
	Reroll,
	/** Heal: gives the player Magnitude health back, up to their maximum. Can't be used at full health. */
	Heal
};

UCLASS(BlueprintType)
class CHAOSCARNIVAL_API UUtilityItemDefinition : public UItemDefinition
{
	GENERATED_BODY()

public:
	UUtilityItemDefinition();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Utility")
	EUtilityEffect Effect = EUtilityEffect::ExtraSteps;

	/** Strength of the effect. What it counts depends on Effect: steps, blocked hits, extra spins or health. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Utility", meta = (ClampMin = 1))
	int32 Magnitude = 1;

	/**
	 * True if the item heals and the player already has full health, so using it now would waste it.
	 * @param Item Any item. Only healing items can be wasted.
	 * @param Health The player's health. Without it there is nothing to heal.
	 */
	static bool IsWastedHeal(const UItemDefinition& Item, const UHealthComponent* Health);
};
