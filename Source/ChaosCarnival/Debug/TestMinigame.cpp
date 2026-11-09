#include "TestMinigame.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"

namespace
{
	// A small range, so players often tie.
	constexpr int32 MaxTestScore = 3;
}

/**
 * Gives every player a random score.
 */
void ATestMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		SetScore(Player, static_cast<float>(FMath::RandRange(0, MaxTestScore)));
	}
}
