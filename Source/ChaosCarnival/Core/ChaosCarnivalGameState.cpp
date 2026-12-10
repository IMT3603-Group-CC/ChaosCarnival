#include "Core/ChaosCarnivalGameState.h"
#include "Audio/BoardMusicComponent.h"
#include "Net/UnrealNetwork.h"

AChaosCarnivalGameState::AChaosCarnivalGameState()
{
	BoardMusic = CreateDefaultSubobject<UBoardMusicComponent>(TEXT("BoardMusic"));
}

void AChaosCarnivalGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AChaosCarnivalGameState, TurnPhase);
	DOREPLIFETIME(AChaosCarnivalGameState, ActivePlayerIndex);
	DOREPLIFETIME(AChaosCarnivalGameState, RoundNumber);
	DOREPLIFETIME(AChaosCarnivalGameState, MaxRounds);
}

/**
 * @brief Stores the new turn state on the server. Clients receive it through replication.
 * The listen-server host gets no OnRep, so the change is broadcast here directly.
 */
void AChaosCarnivalGameState::SetTurnState(ETurnPhase NewPhase, int32 NewActivePlayerIndex, int32 NewRoundNumber,
	int32 NewMaxRounds)
{
	if (!HasAuthority())
	{
		return;
	}

	if (TurnPhase == NewPhase && ActivePlayerIndex == NewActivePlayerIndex && RoundNumber == NewRoundNumber
		&& MaxRounds == NewMaxRounds)
	{
		return;
	}

	TurnPhase = NewPhase;
	ActivePlayerIndex = NewActivePlayerIndex;
	RoundNumber = NewRoundNumber;
	MaxRounds = NewMaxRounds;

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
		&& RoundNumber == BroadcastRoundNumber
		&& MaxRounds == BroadcastMaxRounds)
	{
		return;
	}

	BroadcastPhase = TurnPhase;
	BroadcastActivePlayerIndex = ActivePlayerIndex;
	BroadcastRoundNumber = RoundNumber;
	BroadcastMaxRounds = MaxRounds;

	OnTurnStateChanged.Broadcast(TurnPhase, ActivePlayerIndex, RoundNumber);
}
