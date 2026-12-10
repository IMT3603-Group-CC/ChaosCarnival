#include "LobbyGameState.h"

#include "Net/UnrealNetwork.h"

void ALobbyGameState::SetRoundCount(int32 NewRoundCount)
{
	RoundCount = NewRoundCount;
	ForceNetUpdate();
}

void ALobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALobbyGameState, RoundCount);
}
