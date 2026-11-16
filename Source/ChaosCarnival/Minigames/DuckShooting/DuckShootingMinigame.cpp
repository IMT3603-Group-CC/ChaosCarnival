#include "DuckShootingMinigame.h"

#include "Minigames/DuckShooting/DuckShooter.h"
#include "Minigames/DuckShooting/DuckTarget.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"

#define LOCTEXT_NAMESPACE "DuckShootingMinigame"

ADuckShootingMinigame::ADuckShootingMinigame()
{
	MinigameName = LOCTEXT("Name", "Duck Shooting");
	Instructions = LOCTEXT(
		"Instructions",
		"Shoot as many ducks as you can before time runs out. Golden ducks are worth more."
	);

	TimeLimit = 30.f;
	bHigherScoreWins = true;
	PawnClass = ADuckShooter::StaticClass();
}

/**
 * Gives the player the duck's points if the duck is still standing. The first hit to reach the server gets the duck.
 * @param Player The player who shot
 * @param Duck The duck they hit
 * @return True if the hit counted
 */
bool ADuckShootingMinigame::RegisterHit(AChaosCarnivalPlayerState* Player, ADuckTarget* Duck)
{
	if (!IsRunning() || !Duck || !GetPlayers().Contains(Player))
	{
		return false;
	}

	if (!Duck->TryKnockDown())
	{
		return false;
	}

	AddScore(Player, static_cast<float>(Duck->GetPoints()));
	return true;
}

/**
 * Connects each player's pawn to the minigame. The MinigameManager has already given every player their pawn.
 */
void ADuckShootingMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		if (ADuckShooter* Shooter = Player ? Player->GetPawn<ADuckShooter>() : nullptr)
		{
			Shooter->SetMinigame(this);
		}
	}
}

#undef LOCTEXT_NAMESPACE
