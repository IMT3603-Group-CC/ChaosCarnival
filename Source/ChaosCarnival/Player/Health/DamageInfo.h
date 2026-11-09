#pragma once

#include "CoreMinimal.h"
#include "DamageInfo.generated.h"

class AActor;
class APlayerState;

/**
 * @brief What kind of thing caused damage.
 */
UENUM(BlueprintType)
enum class EDamageSourceType : uint8
{
    Unknown,
    Player,
    Weapon,
    Trap,
    Event
};

/**
 * @brief Information about a single hit: how much, what kind, and who or what caused it.
 *
 * Only Amount is required. The rest is optional and filled in when known.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FDamageInfo
{
    GENERATED_BODY()

    /** @brief Damage to apply (must be positive). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage")
    int32 Amount = 0;

    /** @brief What kind of source dealt the damage. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage")
    EDamageSourceType SourceType = EDamageSourceType::Unknown;

    /** @brief The actor that dealt the damage, such as a trap or weapon (optional). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage")
    TObjectPtr<AActor> DamageCauser = nullptr;

    /** @brief The player responsible for the damage, if any (optional). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage")
    TObjectPtr<APlayerState> InstigatorPlayer = nullptr;
};