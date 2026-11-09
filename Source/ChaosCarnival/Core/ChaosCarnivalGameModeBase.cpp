#include "ChaosCarnivalGameModeBase.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "UI/ChaosCarnivalHUD.h"

AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	HUDClass = AChaosCarnivalHUD::StaticClass();
	PlayerStateClass = AChaosCarnivalPlayerState::StaticClass();
}
