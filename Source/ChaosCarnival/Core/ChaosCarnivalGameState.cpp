#include "Core/ChaosCarnivalGameState.h"
#include "Net/UnrealNetwork.h"

void AChaosCarnivalGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AChaosCarnivalGameState, TurnPhase);
	DOREPLIFETIME(AChaosCarnivalGameState, ActivePlayerIndex);
	DOREPLIFETIME(AChaosCarnivalGameState, RoundNumber);
	DOREPLIFETIME(AChaosCarnivalGameState, SlotSpinState);
}

/**
 * @brief Stores the slot machine's spin state on the server. Clients receive it through replication;
 * the listen-server host gets no OnRep, so the change is broadcast here directly.
 */
void AChaosCarnivalGameState::SetSlotSpinState(const FSlotSpinState& NewState)
{
	if (!HasAuthority())
	{
		return;
	}

	SlotSpinState = NewState;

	// Clients should start the reels as close to the server as possible.
	ForceNetUpdate();
	OnSlotSpinStateChanged.Broadcast(SlotSpinState);
}

void AChaosCarnivalGameState::OnRep_SlotSpinState()
{
	OnSlotSpinStateChanged.Broadcast(SlotSpinState);
}

/**
 * @brief Stores the new turn state on the server. Clients receive it through replication.
 * The listen-server host gets no OnRep, so the change is broadcast here directly.
 */
void AChaosCarnivalGameState::SetTurnState(ETurnPhase NewPhase, int32 NewActivePlayerIndex, int32 NewRoundNumber)
{
	if (!HasAuthority())
	{
		return;
	}

	if (TurnPhase == NewPhase && ActivePlayerIndex == NewActivePlayerIndex && RoundNumber == NewRoundNumber)
	{
		return;
	}

	TurnPhase = NewPhase;
	ActivePlayerIndex = NewActivePlayerIndex;
	RoundNumber = NewRoundNumber;

	// Turn changes are rare and the HUD should react straight away.
	ForceNetUpdate();
	BroadcastIfChanged();
}

void AChaosCarnivalGameState::OnRep_TurnState()
{
	BroadcastIfChanged();
}

void AChaosCarnivalGameState::BroadcastIfChanged()
{
	if (TurnPhase == BroadcastPhase
		&& ActivePlayerIndex == BroadcastActivePlayerIndex
		&& RoundNumber == BroadcastRoundNumber)
	{
		return;
	}

	BroadcastPhase = TurnPhase;
	BroadcastActivePlayerIndex = ActivePlayerIndex;
	BroadcastRoundNumber = RoundNumber;

	OnTurnStateChanged.Broadcast(TurnPhase, ActivePlayerIndex, RoundNumber);
}
