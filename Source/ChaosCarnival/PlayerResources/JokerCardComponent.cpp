#include "JokerCardComponent.h"
#include "Net/UnrealNetwork.h"

UJokerCardComponent::UJokerCardComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UJokerCardComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UJokerCardComponent, JokerCards);
}

/**
 * @brief Awards Joker Cards (server only). Capped at MAX_int32.
 * @param Amount Cards to add. Must be positive.
 */
void UJokerCardComponent::AddJokerCards(int32 Amount)
{
	if (!IsServer() || Amount <= 0) return;

	const int32 Old = JokerCards;
	JokerCards = (int32)FMath::Min<int64>((int64)JokerCards + Amount, MAX_int32);
	if (JokerCards != Old)
	{
		OnJokerCardsChanged.Broadcast(JokerCards, JokerCards - Old);
		GetOwner()->ForceNetUpdate();
	}
}

/**
 * @brief Removes Joker Cards (server only).
 * @param Amount Cards to remove. Must be positive.
 * @return true if removed; false if not server, invalid amount, or too few cards.
 */
bool UJokerCardComponent::RemoveJokerCards(int32 Amount)
{
	if (!IsServer() || Amount <= 0 || JokerCards < Amount) return false;

	const int32 Old = JokerCards;
	JokerCards -= Amount;
	OnJokerCardsChanged.Broadcast(JokerCards, JokerCards - Old);
	GetOwner()->ForceNetUpdate();
	return true;
}

/**
 * @brief Moves Joker Cards from this player to another (server only).
 * @param Receiver The receiving player's component. Must be valid and not this one.
 * @param Amount Cards to transfer. Must be positive.
 * @return true if transferred; false otherwise.
 */
bool UJokerCardComponent::TransferJokerCards(UJokerCardComponent* Receiver, int32 Amount)
{
	if (!IsServer() || !IsValid(Receiver) || Receiver == this) return false;

	if (!RemoveJokerCards(Amount)) return false;
	Receiver->AddJokerCards(Amount);
	return true;
}

void UJokerCardComponent::CopyFrom(const UJokerCardComponent& Other)
{
	JokerCards = Other.JokerCards;
}

void UJokerCardComponent::OnRep_JokerCards(int32 OldJokerCards)
{
	OnJokerCardsChanged.Broadcast(JokerCards, JokerCards - OldJokerCards);
}

bool UJokerCardComponent::IsServer() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}