// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"
#include "TrapItemDefinition.generated.h"

class AActor;
class UAnimSequence;
class USkeletalMesh;

UENUM(BlueprintType)
enum class ETrapEffect : uint8
{
	/** Removes Magnitude health from the player who triggers the trap. */
	Damage,
	/** Takes Magnitude tickets from the player who triggers the trap and gives them to the trap's owner. */
	StealTickets,
	/** Makes the player who triggers the trap skip their next Magnitude turns. */
	SkipTurn
};

UCLASS(BlueprintType)
class CHAOSCARNIVAL_API UTrapItemDefinition : public UItemDefinition
{
	GENERATED_BODY()

public:
	UTrapItemDefinition();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trap")
	ETrapEffect Effect = ETrapEffect::Damage;

	/** Strength of the effect. What it counts depends on Effect: health, tickets or turns. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trap", meta = (ClampMin = 1))
	int32 Magnitude = 1;

	/** Actor spawned on the board when the trap is placed. An ATrapMarker shows TriggerModel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trap")
	TSoftClassPtr<AActor> TrapActor;

	/** @brief The trap as it waits on the board. TriggerAnimation plays on it when a rival lands there. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trap")
	TSoftObjectPtr<USkeletalMesh> TriggerModel;

	/** @brief The trap going off. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trap")
	TSoftObjectPtr<UAnimSequence> TriggerAnimation;

	/**
	 * @brief Where the use animation puts the trap down, from the user's character model (forward is +Y).
	 * The trap is shown there, so it stays where the player put it.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trap")
	FVector DropOffset = FVector::ZeroVector;
};
