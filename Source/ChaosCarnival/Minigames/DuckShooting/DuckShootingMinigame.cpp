#include "DuckShootingMinigame.h"

#include "Minigames/DuckShooting/DuckShooter.h"
#include "Minigames/DuckShooting/DuckTarget.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

#define LOCTEXT_NAMESPACE "DuckShootingMinigame"

ADuckShootingMinigame::ADuckShootingMinigame()
{
	MinigameName = LOCTEXT("Name", "Duck Shooting");
	Intro = LOCTEXT(
		"Intro",
		"Step right up to the shooting gallery! Clown ducks glide back and forth across the booth."
	);
	Controls = LOCTEXT(
		"Controls",
		"Mouse: aim\n"
		"Left mouse button: shoot"
	);
	Instructions = LOCTEXT(
			"Instructions",
			"Wait for the clock to say GO, then shoot as many ducks as you can before time runs out.\n"
			"Everyone shoots at the same ducks, so be quick. A shot duck pops and comes back a moment later.\n"
			"Golden ducks are worth more. Miss 3 shots in a row and you lose 1 point. The most points wins."
	);

	TimeLimit = 30.f;
	bHigherScoreWins = true;
	PawnClass = ADuckShooter::StaticClass();

	// Everyone waits for GO on the countdown clock in the level, so nobody gets a head start on the ducks.
	StartCountdownTime = 3.f;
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
 * Takes points from a player who missed too many shots in a row. Their score can go below 0.
 * @param Player The player who missed
 * @return True if the points were taken
 */
bool ADuckShootingMinigame::RegisterMissPenalty(AChaosCarnivalPlayerState* Player)
{
	if (!IsRunning() || !GetPlayers().Contains(Player))
	{
		return false;
	}

	AddScore(Player, -static_cast<float>(MissPenalty));
	return true;
}

/**
 * Starts the barker's countdown on every player's machine, so its "GO!" comes when shots start to count.
 * The minigame only runs on the server, so it tells each player through their pawn.
 * @param Seconds How long until GO
 */
void ADuckShootingMinigame::OnMinigameCountdownStarted_Implementation(float Seconds)
{
	Super::OnMinigameCountdownStarted_Implementation(Seconds);

	// Sent now and not at GO: the barker says "3, 2, 1" before GO, and is skipped once it is too late to hear that.
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double GoServerTime = (GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) + Seconds;
	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		if (ADuckShooter* Shooter = Player ? Player->GetPawn<ADuckShooter>() : nullptr)
		{
			Shooter->ClientPlayCountdown(GoServerTime);
		}
	}
}

/**
 * Runs at GO: connects each player's pawn to the minigame. The MinigameManager has already given every player their pawn.
 * The time limit has just started, so each pawn's clock counts down the full time limit from GO.
 * Until now the pawns had no minigame, so the server ignored shots fired during the countdown.
 */
void ADuckShootingMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		SetScore(Player, 0.f);

		if (ADuckShooter* Shooter = Player ? Player->GetPawn<ADuckShooter>() : nullptr)
		{
			Shooter->SetMinigame(this);
		}
	}
}

#undef LOCTEXT_NAMESPACE
