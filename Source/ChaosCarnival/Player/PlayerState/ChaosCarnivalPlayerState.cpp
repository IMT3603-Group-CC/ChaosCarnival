#include "ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/Health/HealthComponent.h"

/**
 * @brief Creates one component per feature for this player.
 */
AChaosCarnivalPlayerState::AChaosCarnivalPlayerState()
{
	TicketComponent = CreateDefaultSubobject<UTicketComponent>(TEXT("TicketComponent"));
	JokerCardComponent = CreateDefaultSubobject<UJokerCardComponent>(TEXT("JokerCardComponent"));
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
}

/**
 * @brief Copies all components to the new PlayerState during seamless travel.
 * @param PlayerState The new PlayerState in the next level.
 */
void AChaosCarnivalPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	AChaosCarnivalPlayerState* NewPS = Cast<AChaosCarnivalPlayerState>(PlayerState);
	if (!NewPS) return;

	if (TicketComponent && NewPS->TicketComponent)
	{
		NewPS->TicketComponent->CopyFrom(*TicketComponent);
	}
	if (JokerCardComponent && NewPS->JokerCardComponent)
	{
		NewPS->JokerCardComponent->CopyFrom(*JokerCardComponent);
	}
	if (HealthComponent && NewPS->HealthComponent)
	{
		NewPS->HealthComponent->CopyFrom(*HealthComponent);
	}
}