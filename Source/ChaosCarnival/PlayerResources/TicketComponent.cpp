#include "TicketComponent.h"
#include "Net/UnrealNetwork.h"

UTicketComponent::UTicketComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UTicketComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTicketComponent, Tickets);
}

/**
 * @brief Adds tickets (server only). Capped at MAX_int32.
 * @param Amount Tickets to add. Must be positive.
 */
void UTicketComponent::AddTickets(int32 Amount)
{
	if (!IsServer() || Amount <= 0) return;

	const int32 Old = Tickets;
	Tickets = (int32)FMath::Min<int64>((int64)Tickets + Amount, MAX_int32);
	if (Tickets != Old)
	{
		OnTicketsChanged.Broadcast(Tickets, Tickets - Old);
		GetOwner()->ForceNetUpdate();
	}
}

/**
 * @brief Spends tickets (server only).
 * @param Amount Tickets to spend. Must be positive.
 * @return true if spent; false if not server, invalid amount, or not enough tickets.
 */
bool UTicketComponent::SpendTickets(int32 Amount)
{
	if (!IsServer() || Amount <= 0 || Tickets < Amount) return false;

	const int32 Old = Tickets;
	Tickets -= Amount;
	OnTicketsChanged.Broadcast(Tickets, Tickets - Old);
	GetOwner()->ForceNetUpdate();
	return true;
}

void UTicketComponent::CopyFrom(const UTicketComponent& Other)
{
	Tickets = Other.Tickets;
}

void UTicketComponent::OnRep_Tickets(int32 OldTickets)
{
	OnTicketsChanged.Broadcast(Tickets, Tickets - OldTickets);
}

bool UTicketComponent::IsServer() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}