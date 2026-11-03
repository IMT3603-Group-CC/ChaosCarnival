#include "ChaosCarnivalGameModeBase.h"
#include "PlayerState/ChaosCarnivalPlayerState.h"

AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	PlayerStateClass = AChaosCarnivalPlayerState::StaticClass();
}