#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "TicketPlayerState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTicketsChanged, int32, NewTickets, int32, Delta);

UCLASS()
class CHAOSCARNIVAL_API ATicketPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ATicketPlayerState();

	UFUNCTION(BlueprintPure, Category="Tickets")
	int32 GetTickets() const { return Tickets; }

	// Server only
	UFUNCTION(BlueprintCallable, Category="Tickets")
	void AddTickets(int32 Amount);

	// Server only. Returns false if the player can't afford it.
	UFUNCTION(BlueprintCallable, Category="Tickets")
	bool SpendTickets(int32 Amount);

	UFUNCTION(BlueprintPure, Category="Tickets")
	bool CanAfford(int32 Amount) const { return Tickets >= Amount; }

	// Bind your HUD to this
	UPROPERTY(BlueprintAssignable, Category="Tickets")
	FOnTicketsChanged OnTicketsChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UPROPERTY(ReplicatedUsing=OnRep_Tickets, VisibleAnywhere, BlueprintReadOnly, Category="Tickets")
	int32 Tickets = 0;

	UFUNCTION()
	void OnRep_Tickets(int32 OldTickets);
};