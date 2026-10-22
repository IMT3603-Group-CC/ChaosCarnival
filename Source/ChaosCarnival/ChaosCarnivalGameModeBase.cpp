#include "ChaosCarnivalGameModeBase.h"
#include "TicketPlayerState.h"

AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	PlayerStateClass = ATicketPlayerState::StaticClass();
}