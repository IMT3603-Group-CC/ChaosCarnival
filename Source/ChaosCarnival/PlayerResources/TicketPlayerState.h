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
 * @brief Delegate fired when a player's Joker Card count changes.
 * @param NewJokerCards Current Joker Card count after change
 * @param Delta Amount changed (positive for gain, negative for loss)
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnJokerCardsChanged, int32, NewJokerCards, int32, Delta);

class UHealthComponent;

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
	
	/** @brief Gets this player's health component. */
	UFUNCTION(BlueprintPure, Category="Health")
	UHealthComponent* GetHealthComponent() const { return HealthComponent; }
	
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

	
	/**
	 * @brief Gets the current Joker Card count.
	 * @return Number of Joker Cards owned
	 */
	UFUNCTION(BlueprintPure, Category="Joker Cards")
	int32 GetJokerCards() const { return JokerCards; }

	/**
	 * @brief Awards Joker Cards to the player (server only).
	 * @param Amount Cards to add (must be positive)
	 */
	UFUNCTION(BlueprintCallable, Category="Joker Cards")
	void AddJokerCards(int32 Amount = 1);

	/**
	 * @brief Removes Joker Cards from the player (server only).
	 * @param Amount Cards to remove (must be positive)
	 * @return true if successful; false if the player owns too few cards or not server
	 */
	UFUNCTION(BlueprintCallable, Category="Joker Cards")
	bool RemoveJokerCards(int32 Amount = 1);

	/**
	 * @brief Moves Joker Cards from this player to another (server only).
	 * @param Receiver Player receiving the cards (must be a different player)
	 * @param Amount Cards to transfer (must be positive)
	 * @return true if successful; false if invalid receiver, too few cards, or not server
	 */
	UFUNCTION(BlueprintCallable, Category="Joker Cards")
	bool TransferJokerCards(ATicketPlayerState* Receiver, int32 Amount = 1);

	/**
	 * @brief Fired when the Joker Card count changes.
	 * Bind to this for HUD updates.
	 */
	UPROPERTY(BlueprintAssignable, Category="Joker Cards")
	FOnJokerCardsChanged OnJokerCardsChanged;

protected:
	
	/** @brief The player's health. Lives on the PlayerState so it survives respawns. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Health")
	TObjectPtr<UHealthComponent> HealthComponent;
	
	/**
     * @brief Copies Tickets and Joker Cards to the new PlayerState during seamless travel.
     * @param PlayerState The new PlayerState created in the next level
     */
    virtual void CopyProperties(APlayerState* PlayerState) override;
	
	/** @brief Current ticket balance (replicated to clients) */
	UPROPERTY(ReplicatedUsing=OnRep_Tickets, VisibleAnywhere, BlueprintReadOnly, Category="Tickets")
	int32 Tickets = 0;

	/**
	 * @brief Called on clients when Tickets replicates from server.
	 * @param OldTickets Previous ticket value
	 */
	UFUNCTION()
	void OnRep_Tickets(int32 OldTickets);
	
	/** @brief Current Joker Card count (replicated to clients) */
	UPROPERTY(ReplicatedUsing=OnRep_JokerCards, VisibleAnywhere, BlueprintReadOnly, Category="Joker Cards")
	int32 JokerCards = 0;

	/**
	 * @brief Called on clients when JokerCards replicates from server.
	 * @param OldJokerCards Previous Joker Card count
	 */
	UFUNCTION()
	void OnRep_JokerCards(int32 OldJokerCards);
};