#include "LobbyPlayerState.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Net/UnrealNetwork.h"

void ALobbyPlayerState::SetIsHost(bool bNewIsHost)
{
	bIsHost = bNewIsHost;
	ForceNetUpdate();
}

void ALobbyPlayerState::SetSlabIndex(int32 NewSlabIndex)
{
	SlabIndex = NewSlabIndex;
	ForceNetUpdate();
}

void ALobbyPlayerState::SetCharacterIndex(int32 NewCharacterIndex)
{
	CharacterIndex = NewCharacterIndex;
	ForceNetUpdate();
}

/**
 * Called on the server during the travel to the board, with the player's new PlayerState there.
 * The board's TurnManager keeps a character the player already has, as long as nobody else has it.
 */
void ALobbyPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	if (AChaosCarnivalPlayerState* BoardPlayer = Cast<AChaosCarnivalPlayerState>(PlayerState))
	{
		BoardPlayer->SetCharacterIndex(CharacterIndex);
	}
}

void ALobbyPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALobbyPlayerState, bIsHost);
	DOREPLIFETIME(ALobbyPlayerState, SlabIndex);
	DOREPLIFETIME(ALobbyPlayerState, CharacterIndex);
}
