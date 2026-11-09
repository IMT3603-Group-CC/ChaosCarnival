#include "PlayerStatusComponent.h"
#include "Net/UnrealNetwork.h"

UPlayerStatusComponent::UPlayerStatusComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

/**
 * @brief Registers the replicated properties.
 * @param OutLifetimeProps Output array of replicated properties.
 */
void UPlayerStatusComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPlayerStatusComponent, bIsActiveTurn);
	DOREPLIFETIME(UPlayerStatusComponent, TurnIndex);
}

/**
 * @brief Sets whether it is this player's turn (server only).
 * @param bActive True if it is now this player's turn.
 */
void UPlayerStatusComponent::SetActiveTurn(bool bActive)
{
	if (!IsServer() || bIsActiveTurn == bActive) return;

	bIsActiveTurn = bActive;
	GetOwner()->ForceNetUpdate();
}

/**
 * @brief Sets the player's position in the turn order (server only).
 * @param NewTurnIndex The new turn index.
 */
void UPlayerStatusComponent::SetTurnIndex(int32 NewTurnIndex)
{
	if (!IsServer() || TurnIndex == NewTurnIndex) return;

	TurnIndex = NewTurnIndex;
	GetOwner()->ForceNetUpdate();
}

/**
 * @brief Copies the turn index during seamless travel. The active flag is set again by the TurnManager.
 * @param Other The component to copy from.
 */
void UPlayerStatusComponent::CopyFrom(const UPlayerStatusComponent& Other)
{
	TurnIndex = Other.TurnIndex;
}

bool UPlayerStatusComponent::IsServer() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}