#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TicketComponent.generated.h"

/**
 * @brief Delegate fired when the ticket balance changes.
 * @param NewTickets Current balance after the change
 * @param Delta Amount changed (positive for gain, negative for spend)
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTicketsChanged, int32, NewTickets, int32, Delta);

/**
 * @brief Per-player Tickets, the main match currency.
 * Every player starts at 0. All changes are server-authoritative.
 */
UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UTicketComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTicketComponent();

    /** @brief Gets the current ticket balance. */
    UFUNCTION(BlueprintPure, Category="Tickets")
    int32 GetTickets() const { return Tickets; }

    /** @brief True if the player has at least Amount tickets. */
    UFUNCTION(BlueprintPure, Category="Tickets")
    bool CanAfford(int32 Amount) const { return Tickets >= Amount; }

    /**
     * @brief Adds tickets (server only). Capped at MAX_int32.
     * @param Amount Tickets to add (must be positive)
     */
    UFUNCTION(BlueprintCallable, Category="Tickets")
    void AddTickets(int32 Amount);

    /**
     * @brief Spends tickets (server only).
     * @param Amount Tickets to spend (must be positive)
     * @return true if spent; false if not server, invalid amount, or not enough tickets
     */
    UFUNCTION(BlueprintCallable, Category="Tickets")
    bool SpendTickets(int32 Amount);

    /** @brief Copies the balance from another component. Used during seamless travel. */
    void CopyFrom(const UTicketComponent& Other);

    /** @brief Fired when the balance changes. Bind to this for HUD updates. */
    UPROPERTY(BlueprintAssignable, Category="Tickets")
    FOnTicketsChanged OnTicketsChanged;

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    /** @brief Current ticket balance (replicated). */
    UPROPERTY(ReplicatedUsing=OnRep_Tickets, VisibleAnywhere, BlueprintReadOnly, Category="Tickets")
    int32 Tickets = 0;

    /** @brief Called on clients when Tickets replicates. */
    UFUNCTION()
    void OnRep_Tickets(int32 OldTickets);

private:
    /** @brief True if this runs on the server. */
    bool IsServer() const;
};