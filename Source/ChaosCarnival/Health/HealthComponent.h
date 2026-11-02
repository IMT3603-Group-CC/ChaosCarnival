#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HealthComponent.generated.h"

/**
 * @brief Delegate fired when health changes.
 *
 * @param NewHealth Current health after the change
 * @param MaxHealth Current maximum health
 * @param Delta Amount changed (negative for damage, positive for healing)
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnHealthChanged, int32, NewHealth, int32, MaxHealth, int32, Delta);

/**
 * @brief Delegate fired when health reaches zero.
 *
 * @param DeadActor The actor that owns this component (the player's PlayerState)
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDied, AActor*, DeadActor);

/**
 * @brief Replicated health with a common damage entry point.
 *
 * Attached to the player's PlayerState, so health survives respawns and
 * level changes. All changes are server-authoritative.
 */
UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UHealthComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UHealthComponent();

    /** @brief Gets current health. */
    UFUNCTION(BlueprintPure, Category="Health")
    int32 GetHealth() const { return Health; }

    /** @brief Gets maximum health. */
    UFUNCTION(BlueprintPure, Category="Health")
    int32 GetMaxHealth() const { return MaxHealth; }

    /** @brief Gets health as a 0 to 1 value, for health bars. */
    UFUNCTION(BlueprintPure, Category="Health")
    float GetHealthPercent() const { return MaxHealth > 0 ? (float)Health / (float)MaxHealth : 0.f; }

    /** @brief True once health has reached zero. */
    UFUNCTION(BlueprintPure, Category="Health")
    bool IsDead() const { return bIsDead; }

    /**
     * @brief Common entry point for all damage: weapons, traps, events and players (server only).
     * @param Amount Damage to apply (must be positive)
     * @param DamageCauser Actor that caused the damage (optional)
     * @return Damage actually applied
     */
    UFUNCTION(BlueprintCallable, Category="Health")
    int32 ApplyDamage(int32 Amount, AActor* DamageCauser = nullptr);

    /**
     * @brief Restores health, capped at MaxHealth (server only). Does nothing if dead.
     * @param Amount Health to restore (must be positive)
     * @return Health actually restored
     */
    UFUNCTION(BlueprintCallable, Category="Health")
    int32 Heal(int32 Amount);

    /** @brief Copies health values from another component. Used during seamless travel. */
    void CopyFrom(const UHealthComponent& Other);

    /** @brief Fired when health changes. Bind to this for HUD updates. */
    UPROPERTY(BlueprintAssignable, Category="Health")
    FOnHealthChanged OnHealthChanged;

    /** @brief Fired when health reaches zero. The GameMode and turn system can bind to this. */
    UPROPERTY(BlueprintAssignable, Category="Health")
    FOnDied OnDied;

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    /** @brief Sets starting health from Project Settings (server only). */
    virtual void InitializeComponent() override;

    /** @brief Current health (replicated). */
    UPROPERTY(ReplicatedUsing=OnRep_Health, VisibleAnywhere, BlueprintReadOnly, Category="Health")
    int32 Health = 0;

    /** @brief Maximum health (replicated). */
    UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Health")
    int32 MaxHealth = 0;

    /** @brief Whether health has reached zero (replicated). */
    UPROPERTY(ReplicatedUsing=OnRep_IsDead, VisibleAnywhere, BlueprintReadOnly, Category="Health")
    bool bIsDead = false;

    /** @brief Called on clients when Health replicates. */
    UFUNCTION()
    void OnRep_Health(int32 OldHealth);

    /** @brief Called on clients when bIsDead replicates. */
    UFUNCTION()
    void OnRep_IsDead();

private:
    /** @brief True if this runs on the server. */
    bool IsServer() const;

    /** @brief Marks as dead and broadcasts OnDied (server only). */
    void HandleDeath();
};