#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JokerCardComponent.generated.h"

/**
 * @brief Delegate fired when the Joker Card count changes.
 * @param NewJokerCards Current count after the change
 * @param Delta Amount changed (positive for gain, negative for loss)
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnJokerCardsChanged, int32, NewJokerCards, int32, Delta);

/**
 * @brief Per-player Joker Cards, the primary victory resource.
 * Acquisition (minigames, events, tiles) is handled elsewhere.
 * All changes are server-authoritative.
 */
UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UJokerCardComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UJokerCardComponent();

    /** @brief Gets the current Joker Card count. */
    UFUNCTION(BlueprintPure, Category="Joker Cards")
    int32 GetJokerCards() const { return JokerCards; }

    /**
     * @brief Awards Joker Cards (server only). Capped at MAX_int32.
     * @param Amount Cards to add (must be positive)
     */
    UFUNCTION(BlueprintCallable, Category="Joker Cards")
    void AddJokerCards(int32 Amount = 1);

    /**
     * @brief Removes Joker Cards (server only).
     * @param Amount Cards to remove (must be positive)
     * @return true if removed; false if not server, invalid amount, or too few cards
     */
    UFUNCTION(BlueprintCallable, Category="Joker Cards")
    bool RemoveJokerCards(int32 Amount = 1);

    /**
     * @brief Moves Joker Cards from this player to another (server only).
     * @param Receiver The receiving player's Joker Card component (must be another player)
     * @param Amount Cards to transfer (must be positive)
     * @return true if transferred; false otherwise
     */
    UFUNCTION(BlueprintCallable, Category="Joker Cards")
    bool TransferJokerCards(UJokerCardComponent* Receiver, int32 Amount = 1);

    /** @brief Copies the count from another component. Used during seamless travel. */
    void CopyFrom(const UJokerCardComponent& Other);

    /** @brief Fired when the count changes. Bind to this for HUD updates. */
    UPROPERTY(BlueprintAssignable, Category="Joker Cards")
    FOnJokerCardsChanged OnJokerCardsChanged;

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    /** @brief Current Joker Card count (replicated). */
    UPROPERTY(ReplicatedUsing=OnRep_JokerCards, VisibleAnywhere, BlueprintReadOnly, Category="Joker Cards")
    int32 JokerCards = 0;

    /** @brief Called on clients when JokerCards replicates. */
    UFUNCTION()
    void OnRep_JokerCards(int32 OldJokerCards);

private:
    /** @brief True if this runs on the server. */
    bool IsServer() const;
};