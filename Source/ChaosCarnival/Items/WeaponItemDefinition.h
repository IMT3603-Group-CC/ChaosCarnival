// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"
#include "WeaponItemDefinition.generated.h"

UENUM(BlueprintType)
enum class EWeaponEffect : uint8
{
	/** Damage: removes Magnitude health from the target. */
	Damage,
	/** Disrupt: pushes the target Magnitude steps backward on the board. */
	PushBack,
	/** Disrupt: takes Magnitude tickets from the target and gives them to the user. */
	StealTickets
};

UCLASS(BlueprintType)
class CHAOSCARNIVAL_API UWeaponItemDefinition : public UItemDefinition
{
	GENERATED_BODY()

public:
	UWeaponItemDefinition();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	EWeaponEffect Effect = EWeaponEffect::Damage;

	/** Strength of the effect. What it counts depends on Effect: health, steps or tickets. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = 1))
	int32 Magnitude = 1;
};
