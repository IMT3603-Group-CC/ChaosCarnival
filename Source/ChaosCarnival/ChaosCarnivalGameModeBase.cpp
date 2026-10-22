#include "ChaosCarnivalGameModeBase.h"
#include "TicketManagenent/TicketPlayerState.h"

AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	PlayerStateClass = ATicketPlayerState::StaticClass();
}