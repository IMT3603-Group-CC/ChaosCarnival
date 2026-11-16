#include "DuckShootingMinigame.h"

#include "Minigames/DuckShooting/DuckShooter.h"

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

#undef LOCTEXT_NAMESPACE
