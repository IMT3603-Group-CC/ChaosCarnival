#include "TicketPlayerState.h"
#include "Net/UnrealNetwork.h"

/**
 * @brief Constructor for ATicketPlayerState.
 * 
 * Initializes a new player state instance with zero tickets at the start of a match.
 */
ATicketPlayerState::ATicketPlayerState()
{
	Tickets = 0; // every player starts a match with 0
}

/**
 * @brief Registers properties for network replication.
 * 
 * Configures which properties should be replicated from the server to all clients.
 * The Tickets property is replicated and triggers OnRep_Tickets when changed on clients.
 * 
 * @param OutLifetimeProps Output array of replicated properties to register.
 */
void ATicketPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATicketPlayerState, Tickets);
}

/**
 * @brief Attempts to spend tickets from the player's balance.
 * 
 * Server-only method that deducts the specified number of tickets from the player's total.
 * Only succeeds if the player has sufficient tickets available.
 * Broadcasts ticket change notification on successful spend.
 * 
 * @param Amount The number of tickets to spend. Must be positive.
 * @return true if the spend was successful; false if the player lacks authority, the amount is invalid, 
 *         or the player has insufficient tickets.
 * 
 * @note This method requires server authority (HasAuthority() must return true).
 * @note Triggers OnTicketsChanged delegate only on successful transaction.
 */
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

/**
 * @brief Attempts to spend tickets from the player's balance.
 * 
 * Server-only method that deducts the specified number of tickets from the player's total.
 * Only succeeds if the player has sufficient tickets available.
 * Broadcasts ticket change notification on successful spend.
 * 
 * @param Amount The number of tickets to spend. Must be positive.
 * @return true if the spend was successful; false if the player lacks authority, the amount is invalid, 
 *         or the player has insufficient tickets.
 * 
 * @note This method requires server authority (HasAuthority() must return true).
 * @note Triggers OnTicketsChanged delegate only on successful transaction.
 */
bool ATicketPlayerState::SpendTickets(int32 Amount)
{
	if (!HasAuthority() || Amount <= 0 || Tickets < Amount) return false;

	const int32 Old = Tickets;
	Tickets -= Amount;
	OnTicketsChanged.Broadcast(Tickets, Tickets - Old);
	return true;
}

/**
 * @brief Replication callback triggered when Tickets value changes on the client.
 * 
 * This callback is automatically invoked by the Unreal Engine replication system when
 * the Tickets property is updated on remote clients. It broadcasts the change to all
 * client-side listeners for UI updates and local gameplay effects.
 * 
 * @param OldTickets The previous ticket count before the replication update.
 * 
 * @note This is called only on clients; server changes are handled directly in AddTickets/SpendTickets.
 * @note Triggers OnTicketsChanged delegate with the new total and calculated delta.
 */
void ATicketPlayerState::OnRep_Tickets(int32 OldTickets)
{
	OnTicketsChanged.Broadcast(Tickets, Tickets - OldTickets); // client-side listeners
}