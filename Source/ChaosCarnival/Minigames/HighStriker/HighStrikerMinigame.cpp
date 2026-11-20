#include "HighStrikerMinigame.h"

#include "Minigames/HighStriker/HighStrikerPawn.h"
#include "Minigames/MinigameManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Results/MatchWinnerLibrary.h"
#include "EngineUtils.h"
#include "TimerManager.h"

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
 * Counts a press from a player, and finishes the minigame when they reach the target.
 * @param Pawn The pawn of the player who pressed
 */
void AHighStrikerMinigame::RegisterPress(AHighStrikerPawn* Pawn)
{
	AChaosCarnivalPlayerState* Player = Pawn ? Pawn->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
	if (!IsRunning() || !Player || !GetPlayers().Contains(Player))
	{
		return;
	}

	const int32 Presses = Pawn->GetPressCount() + 1;
	Pawn->SetPressCount(Presses);
	SetScore(Player, static_cast<float>(Presses));

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: %s has %d/%d presses."),
		*Player->GetPlayerName(),
		Presses,
		TargetPresses
	);

	if (Presses >= TargetPresses)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("High Striker: %s rang the bell!"),
			*Player->GetPlayerName()
		);

		FinishMinigame();
	}
}

/**
 * Connects each player's pawn to the minigame. The MinigameManager has already given every player their pawn.
 */
void AHighStrikerMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		if (AHighStrikerPawn* Pawn = Player ? Player->GetPawn<AHighStrikerPawn>() : nullptr)
		{
			Pawn->SetMinigame(this, TargetPresses);
		}
	}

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