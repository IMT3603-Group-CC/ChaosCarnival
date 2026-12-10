#include "HighStrikerMinigame.h"
#include "GameFramework/GameStateBase.h"

#include "Minigames/HighStriker/HighStrikerPawn.h"
#include "Minigames/MinigameManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Results/MatchWinnerLibrary.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "HighStrikerMinigame"

AHighStrikerMinigame::AHighStrikerMinigame()
{
	MinigameName = LOCTEXT("Name", "High Striker");
	Intro = LOCTEXT(
		"Intro",
		"Step right up to the High Striker! Every player gets their own tower with a bell at the top."
	);
	Controls = LOCTEXT(
		"Controls",
		"Space or left mouse button: mash"
	);
	Instructions = LOCTEXT(
	   "Instructions",
	   "Wait for the clock to say GO, then mash as fast as you can to send your ball up your tower.\n"
	   "The first to ring the bell wins. If time runs out first, the highest ball wins."
	);

	TimeLimit = 0.f;
	bHigherScoreWins = true;
	PawnClass = AHighStrikerPawn::StaticClass();

	// Everyone waits for GO on the countdown clock in the level, so nobody gets a head start on the mashing.
	StartCountdownTime = 3.f;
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
	GetWorldTimerManager().ClearTimer(MashTimer);
	GetWorldTimerManager().ClearTimer(FinishTimer);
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
 * Counts a press from a player. When they reach the target, rings their bell and ends the mashing.
 * No log per press, because that would print a line for every press. EndMash logs everyone's total once.
 * @param Pawn The pawn of the player who pressed
 */
void AHighStrikerMinigame::RegisterPress(AHighStrikerPawn* Pawn)
{
	AChaosCarnivalPlayerState* Player = Pawn ? Pawn->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;

	// The minigame only runs from GO, so presses during the countdown don't count.
	if (!IsRunning() || bMashOver || !Player || !GetPlayers().Contains(Player))
	{
		return;
	}

	const int32 Presses = Pawn->GetPressCount() + 1;
	Pawn->SetPressCount(Presses);
	SetScore(Player, static_cast<float>(Presses));

	if (Presses >= TargetPresses)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("High Striker: %s rang the bell!"),
			*Player->GetPlayerName()
		);

		Pawn->RingBell();
		EndMash();
	}
}


/**
 * Starts the barker's countdown on every player's machine, so its "GO!" comes when presses start to count.
 * The minigame only runs on the server, so it tells each player through their tower.
 * @param Seconds How long until GO
 */
void AHighStrikerMinigame::OnMinigameCountdownStarted_Implementation(float Seconds)
{
	Super::OnMinigameCountdownStarted_Implementation(Seconds);

	// Sent now and not at GO: the barker says "3, 2, 1" before GO, and is skipped once it is too late to hear that.
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double GoServerTime = (GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) + Seconds;
	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		if (AHighStrikerPawn* Pawn = Player ? Player->GetPawn<AHighStrikerPawn>() : nullptr)
		{
			Pawn->ClientPlayCountdown(GoServerTime);
		}
	}
}

/**
 * Runs at GO: lines up the towers of the players who are in, for the last time, connects each pawn to the minigame
 * so its presses count, and starts the MashTime clock.
 * The MinigameManager has already given every player their pawn, and the towers were lined up as that happened.
 */
void AHighStrikerMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	const TArray<AChaosCarnivalPlayerState*> MinigamePlayers = GetPlayers();

	if (!GetCameraForPlayerCount(MinigamePlayers.Num()))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("High Striker: No camera set for %d players. Players look through their own tower's camera."),
			MinigamePlayers.Num()
		);
	}

	// Usually changes nothing. It only moves towers if a player in the match could not be moved into the minigame,
	// because PlaceTowersBeforeStart kept a spot free for them.
	PlaceTowers(MinigamePlayers);

	for (AChaosCarnivalPlayerState* Player : MinigamePlayers)
	{
		if (AHighStrikerPawn* Pawn = Player ? Player->GetPawn<AHighStrikerPawn>() : nullptr)
		{
			Pawn->SetMinigame(this, TargetPresses);
		}
	}

	bMashOver = false;

	// When the time runs out, EndMash locks the presses without ringing a bell.
	if (MashTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(MashTimer, this, &AHighStrikerMinigame::EndMash, MashTime, false);
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: GO! %d players, target %d presses."),
		MinigamePlayers.Num(),
		TargetPresses
	);
}

/**
 * Locks the presses, logs how far everyone got and finishes the minigame after FinishDelay.
 * Called when someone reaches the target, or when MashTime runs out.
 * The balls are not touched, so everyone sees how close they came.
 */
void AHighStrikerMinigame::EndMash()
{
	if (bMashOver || !IsRunning())
	{
		return;
	}

	bMashOver = true;
	GetWorldTimerManager().ClearTimer(MashTimer);

	// One line per player instead of one per press. Only in the server's log, never on screen.
	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		if (const AHighStrikerPawn* Pawn = Player ? Player->GetPawn<AHighStrikerPawn>() : nullptr)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("High Striker: %s ended at %d/%d presses."),
				*Player->GetPlayerName(),
				Pawn->GetPressCount(),
				TargetPresses
			);
		}
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: Mashing is over. Finishing in %.1f seconds."),
		FinishDelay
	);

	// A timer with 0 seconds would never fire, so finish right away instead.
	if (FinishDelay <= 0.f)
	{
		FinishMinigame();
		return;
	}

	GetWorldTimerManager().SetTimer(FinishTimer, this, &AHighStrikerMinigame::FinishMinigame, FinishDelay, false);
}

/**
 * Gets where a tower stands in the row.
 * @param Index The tower's position in the row, from 0
 * @param Count How many towers there are
 */
FTransform AHighStrikerMinigame::GetTowerTransform(int32 Index, int32 Count) const
{
	// Centered on this actor: with 3 towers the offsets are -1, 0 and 1 times the spacing.
	const float Offset = (Index - (Count - 1) * 0.5f) * TowerSpacing;

	FTransform Transform = GetActorTransform();
	Transform.AddToTranslation(GetActorRightVector() * Offset);
	return Transform;
}

/**
 * Gets the camera for this many players.
 * @param Count How many players there are
 * @return The camera, or nothing if none is set for that many players
 */
ACameraActor* AHighStrikerMinigame::GetCameraForPlayerCount(int32 Count) const
{
	const int32 Index = Count - 1;
	return Cameras.IsValidIndex(Index) ? Cameras[Index].Get() : nullptr;
}

/**
 * Lines up the towers of every player in the match and points them at the shared camera, before the minigame starts.
 * Called each time a player takes control of their tower, so the layout and camera are final from the first one.
 */
void AHighStrikerMinigame::PlaceTowersBeforeStart()
{
	// Only the server places towers. This actor does not replicate, so HasAuthority() would be true on clients too.
	// Once the minigame has started, the players are fixed: a late arrival must not move everyone during the countdown,
	// and at GO OnMinigameStarted places the towers of the players who are in.
	if (GetNetMode() == NM_Client || IsCountingDown() || IsRunning())
	{
		return;
	}

	// The same list, in the same order, as the MinigameManager uses when it moves the players in one by one in this
	// same frame. So every tower gets the spot it keeps, and the camera is the one for every player, from the start.
	PlaceTowers(UMatchWinnerLibrary::GetMinigamePlayers(this));
}

/**
 * Moves each player's tower to its spot in the row and points every tower at the camera for that many players.
 * @param TowerPlayers The players in row order. A player who doesn't control a tower yet keeps their spot free.
 */
void AHighStrikerMinigame::PlaceTowers(const TArray<AChaosCarnivalPlayerState*>& TowerPlayers)
{
	ACameraActor* ViewCamera = GetCameraForPlayerCount(TowerPlayers.Num());

	for (int32 Index = 0; Index < TowerPlayers.Num(); Index++)
	{
		AChaosCarnivalPlayerState* Player = TowerPlayers[Index];
		AHighStrikerPawn* Pawn = Player ? Player->GetPawn<AHighStrikerPawn>() : nullptr;

		// Still on the board (their pawn is the board pawn), so there is no tower to move yet.
		if (!Pawn)
		{
			continue;
		}

		Pawn->SetTowerTransform(GetTowerTransform(Index, TowerPlayers.Num()));
		Pawn->SetViewCamera(ViewCamera);
	}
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
