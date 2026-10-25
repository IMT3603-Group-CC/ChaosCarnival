#include "ChaosCarnivalGameModeBase.h"
#include "PlayerResources/TicketPlayerState.h"

AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	PlayerStateClass = ATicketPlayerState::StaticClass();
}