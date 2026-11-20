#include "HighStrikerMinigame.h"

#include "Minigames/MinigameManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Results/MatchWinnerLibrary.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Minigames/HighStriker/HighStrikerPawn.h"

#define LOCTEXT_NAMESPACE "HighStrikerMinigame"

AHighStrikerMinigame::AHighStrikerMinigame()
{
	MinigameName = LOCTEXT("Name", "High Striker");
	Instructions = LOCTEXT(
		"Instructions",
		"Mash Space or the left mouse button to send your ball up the tower. First to ring the bell wins."
	);

	TimeLimit = 30.f;
	bHigherScoreWins = true;
	PawnClass = AHighStrikerPawn::StaticClass();
}

/**
 * Starts the minigame on its own when the level is opened without a MinigameManager, for testing.
 */
void AHighStrikerMinigame::BeginPlay()
{
	Super::BeginPlay();

	// Only the server runs the rules. This actor does not replicate, so HasAuthority() would be true on clients too.
	if (GetNetMode() == NM_Client)
	{
		return;
	}

	// On the board, the MinigameManager starts the minigame.
	const bool bHasManager = static_cast<bool>(TActorIterator<AMinigameManager>(GetWorld()));
	if (bHasManager)
	{
		return;
	}

	GetWorldTimerManager().SetTimer(
		StandaloneStartTimer,
		this,
		&AHighStrikerMinigame::StartWithEveryone,
		StandaloneStartDelay,
		false
	);
}

/**
 * Stops the standalone start timer when the level is unloaded.
 */
void AHighStrikerMinigame::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(StandaloneStartTimer);
	Super::EndPlay(EndPlayReason);
}

/**
 * Starts the minigame with every player in the match. Only used when testing the level on its own.
 */
void AHighStrikerMinigame::StartWithEveryone()
{
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: No MinigameManager found, starting on its own.")
	);

	StartMinigame(UMatchWinnerLibrary::GetPlayersInMatch(this));
}

/**
 * Sets up the minigame once the players are in.
 */
void AHighStrikerMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: Started with %d players, target %d presses."),
		GetPlayers().Num(),
		TargetPresses
	);
}

/**
 * Cleans up the minigame when it is over.
 */
void AHighStrikerMinigame::OnMinigameFinished_Implementation()
{
	Super::OnMinigameFinished_Implementation();

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: Finished.")
	);
}

#undef LOCTEXT_NAMESPACE