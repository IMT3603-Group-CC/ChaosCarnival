#include "TicketPlayerState.h"
#include "Net/UnrealNetwork.h"

ATicketPlayerState::ATicketPlayerState()
{
	Tickets = 0; // every player starts a match with 0
}

void ATicketPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATicketPlayerState, Tickets);
}

void ATicketPlayerState::AddTickets(int32 Amount)
{
	if (!HasAuthority() || Amount <= 0) return;

	const int32 Old = Tickets;
	Tickets = (int32)FMath::Min<int64>((int64)Tickets + Amount, MAX_int32);
	if (Tickets != Old)
	{
		OnTicketsChanged.Broadcast(Tickets, Tickets - Old);
	}
}

bool ATicketPlayerState::SpendTickets(int32 Amount)
{
	if (!HasAuthority() || Amount <= 0 || Tickets < Amount) return false;

	const int32 Old = Tickets;
	Tickets -= Amount;
	OnTicketsChanged.Broadcast(Tickets, Tickets - Old);
	return true;
}

void ATicketPlayerState::OnRep_Tickets(int32 OldTickets)
{
	OnTicketsChanged.Broadcast(Tickets, Tickets - OldTickets); // client-side listeners
}