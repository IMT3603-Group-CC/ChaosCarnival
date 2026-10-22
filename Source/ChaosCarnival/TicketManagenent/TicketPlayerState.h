#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "TicketPlayerState.generated.h"

/**
 * @brief Delegate fired when player tickets change.
 * @param NewTickets Current ticket balance after change
 * @param Delta Amount changed (positive for gain, negative for spend)
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTicketsChanged, int32, NewTickets, int32, Delta);

/**
 * @brief Manages player ticket balance with network replication.
 * 
 * Handles earning and spending tickets across multiplayer sessions.
 * All ticket transactions are server-authoritative.
 */
UCLASS()
class CHAOSCARNIVAL_API ATicketPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	/** @brief Constructor - initializes tickets to 0 */
	ATicketPlayerState();

	/**
	 * @brief Gets the current ticket balance.
	 * @return Current number of tickets
	 */
	UFUNCTION(BlueprintPure, Category="Tickets")
	int32 GetTickets() const { return Tickets; }

	/**
	 * @brief Adds tickets to player balance (server only).
	 * @param Amount Tickets to add (must be positive)
	 */
	UFUNCTION(BlueprintCallable, Category="Tickets")
	void AddTickets(int32 Amount);

	/**
	 * @brief Deducts tickets from player balance (server only).
	 * @param Amount Tickets to spend (must be positive)
	 * @return true if successful; false if insufficient tickets or not server
	 */
	UFUNCTION(BlueprintCallable, Category="Tickets")
	bool SpendTickets(int32 Amount);

	/**
	 * @brief Checks if player has enough tickets.
	 * @param Amount Required ticket amount
	 * @return true if player can afford the amount
	 */
	UFUNCTION(BlueprintPure, Category="Tickets")
	bool CanAfford(int32 Amount) const { return Tickets >= Amount; }

	/**
	 * @brief Fired when ticket balance changes.
	 * Bind to this for HUD updates.
	 */
	UPROPERTY(BlueprintAssignable, Category="Tickets")
	FOnTicketsChanged OnTicketsChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	/** @brief Current ticket balance (replicated to clients) */
	UPROPERTY(ReplicatedUsing=OnRep_Tickets, VisibleAnywhere, BlueprintReadOnly, Category="Tickets")
	int32 Tickets = 0;

	/**
	 * @brief Called on clients when Tickets replicates from server.
	 * @param OldTickets Previous ticket value
	 */
	UFUNCTION()
	void OnRep_Tickets(int32 OldTickets);
};