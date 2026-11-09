#include "ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/Health/HealthComponent.h"
#include "Net/UnrealNetwork.h"
#include "Player/PlayerStatus/PlayerStatusComponent.h"

/**
 * @brief Creates one component per feature for this player.
 */
AChaosCarnivalPlayerState::AChaosCarnivalPlayerState()
{
	TicketComponent = CreateDefaultSubobject<UTicketComponent>(TEXT("TicketComponent"));
	JokerCardComponent = CreateDefaultSubobject<UJokerCardComponent>(TEXT("JokerCardComponent"));
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	PlayerStatusComponent = CreateDefaultSubobject<UPlayerStatusComponent>(TEXT("PlayerStatusComponent"));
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
	if (PlayerStatusComponent && NewPS->PlayerStatusComponent)
	{
		NewPS->PlayerStatusComponent->CopyFrom(*PlayerStatusComponent);
	}
}

void AChaosCarnivalPlayerState::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AChaosCarnivalPlayerState, CurrentTile);
	DOREPLIFETIME(AChaosCarnivalPlayerState, BoardPlayerIndex);
}