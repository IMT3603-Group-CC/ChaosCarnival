#include "ChaosCarnivalGameModeBase.h"
#include "ticketManagenent/TicketPlayerState.h"

AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	PlayerStateClass = ATicketPlayerState::StaticClass();
}