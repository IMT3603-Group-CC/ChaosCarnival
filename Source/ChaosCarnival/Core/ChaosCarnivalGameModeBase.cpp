#include "ChaosCarnivalGameModeBase.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"

AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	PlayerStateClass = AChaosCarnivalPlayerState::StaticClass();
}