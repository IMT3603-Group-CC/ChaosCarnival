// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ItemDefinition.generated.h"

class UTexture2D;
class UAnimSequence;
class USkeletalMesh;
class USoundBase;
class UStaticMesh;

UENUM(BlueprintType)
enum class EItemType : uint8
{
	Weapon,
	Trap,
	Utility,
	Misc
};

/** @brief A sound in an item's use action, played on every machine this many seconds into the action. */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FItemActionSound
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action")
	TSoftObjectPtr<USoundBase> Sound;

	/** @brief Seconds into the action when it plays. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action", meta = (ClampMin = "0", Units = "s"))
	float Seconds = 0.f;
};

/**
 * @brief What a player does when they use an item: a move on their character and the item's own animated model,
 * played together on every machine. The turn waits for it, and the item takes effect partway through.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FItemAction
{
	GENERATED_BODY()

	/** @brief Played once on the user's character. Made for the carnival characters' skeleton. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action")
	TSoftObjectPtr<UAnimSequence> CharacterAnimation;

	/** @brief The item's model. It is placed on the character, and its animation moves it to the hands. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action")
	TSoftObjectPtr<USkeletalMesh> ItemModel;

	/** @brief Played on ItemModel at the same time as CharacterAnimation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action")
	TSoftObjectPtr<UAnimSequence> ItemAnimation;

	/** @brief Seconds in when the item takes effect: the hit lands, the trap is down, the shield is up. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action", meta = (ClampMin = "0", Units = "s"))
	float EffectSeconds = 0.f;

	/** @brief How long the whole action takes. The turn moves on after it. 0 = no action, the item works at once. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action", meta = (ClampMin = "0", Units = "s"))
	float Seconds = 0.f;

	/** @brief The action's sounds, like a cannon's pop when it fires, each at its moment in the action. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Action")
	TArray<FItemActionSound> Sounds;
};

/**
 * Base definition shared by every item. Create one Data Asset per item in the editor.
 */
UCLASS(BlueprintType)
class CHAOSCARNIVAL_API UItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FText Name;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	EItemType Type = EItemType::Misc;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item", meta = (ClampMin = 0))
	int32 Price = 0;

	/** @brief What the user does when they use the item. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FItemAction UseAction;

	/** @brief Pieces that fly off whoever the item hits, e.g. confetti or tickets. Picked at random for each piece. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TArray<TSoftObjectPtr<UStaticMesh>> HitPieces;

	/**
	 * @brief Played on every machine when the item hits a player later, like a trap going off, even if a shield
	 * blocks it. Sounds of the use itself, like a weapon firing, go in UseAction's Sounds.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TSoftObjectPtr<USoundBase> HitSound;
};
