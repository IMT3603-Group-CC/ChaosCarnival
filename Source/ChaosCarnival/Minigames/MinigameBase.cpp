#include "MinigameBase.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

namespace
{
	// Space between players when the minigame has fewer spawn points than players.
	constexpr float FallbackSpawnSpacing = 200.f;
}

AMinigameBase::AMinigameBase()
{
	PrimaryActorTick.bCanEverTick = false;

	// Gives the minigame a location for its spawn points.
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// Ticket payouts for first through fourth place.
	for (const int32 Tickets : {10, 5, 3, 1})
	{
		PlacementRewards.AddDefaulted_GetRef().Tickets = Tickets;
	}

	// The winner of every minigame also gets a Joker Card (team decision). Players tied for 1st place all get one.
	PlacementRewards[0].JokerCards = 1;
}

/**
 * Sets the players, then starts the countdown, or starts the minigame running straight away without one.
 * @param InPlayers The players taking part
 */
void AMinigameBase::StartMinigame(const TArray<AChaosCarnivalPlayerState*>& InPlayers)
{
	if (bIsRunning || bCountingDown)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: %s is already %s."),
			*MinigameName.ToString(),
			bCountingDown ? TEXT("counting down") : TEXT("running")
		);

		return;
	}

	Players.Reset();
	FinishedPlayers.Reset();
	Scores.Reset();
	Results.Reset();
	for (AChaosCarnivalPlayerState* Player : InPlayers)
	{
		if (Player)
		{
			Players.Add(Player);
		}
	}

	// A timer with 0 seconds would never fire, so start right away instead.
	if (StartCountdownTime <= 0.f)
	{
		StartRunning();
		return;
	}

	// The players are set, so RemovePlayer and FinishMinigame already work, but nothing counts until GO.
	bCountingDown = true;
	GetWorldTimerManager().SetTimer(CountdownTimer, this, &AMinigameBase::StartRunning, StartCountdownTime, false);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%s: Counting down with %d players. GO in %.1f seconds."),
		*MinigameName.ToString(),
		Players.Num(),
		StartCountdownTime
	);

	// Only the server tells the players and the clock. Most minigames do not replicate, so HasAuthority() would be
	// true on clients too.
	if (GetNetMode() == NM_Client)
	{
		return;
	}

	OnMinigameCountdownStarted(StartCountdownTime);

	// The subclass may have finished the minigame already. Then there is no GO for the clock to count down to.
	if (bCountingDown)
	{
		OnCountdownStarted.Broadcast(StartCountdownTime);
	}
}

/**
 * Starts the minigame running: starts the time limit and calls OnMinigameStarted.
 * Called at GO after the countdown, or straight from StartMinigame without one.
 */
void AMinigameBase::StartRunning()
{
	bCountingDown = false;
	bIsRunning = true;

	if (TimeLimit > 0.f)
	{
		GetWorldTimerManager().SetTimer(TimeLimitTimer, this, &AMinigameBase::FinishMinigame, TimeLimit, false);
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Minigame %s started with %d players."),
		*MinigameName.ToString(),
		Players.Num()
	);

	OnMinigameStarted();
}

/**
 * Ends the minigame and tells the listeners. Also ends it during the countdown, so the MinigameManager still takes
 * everyone back to the board. Does nothing if it is neither counting down nor running.
 */
void AMinigameBase::FinishMinigame()
{
	if (!bIsRunning && !bCountingDown)
	{
		return;
	}

	if (bCountingDown)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s: Finished during the countdown, before GO."),
			*MinigameName.ToString()
		);
	}

	bIsRunning = false;
	bCountingDown = false;
	GetWorldTimerManager().ClearTimer(TimeLimitTimer);
	GetWorldTimerManager().ClearTimer(CountdownTimer);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Minigame %s finished."),
		*MinigameName.ToString()
	);

	RecordResults();

	OnMinigameFinished();
	OnFinished.Broadcast(this);
}

/**
 * Adds to a player's score while the minigame is running.
 * @param Player The player to give points to
 * @param Amount The points to add
 */
void AMinigameBase::AddScore(AChaosCarnivalPlayerState* Player, float Amount)
{
	SetScore(Player, GetScore(Player) + Amount);
}

/**
 * Sets a player's score while the minigame is running.
 * @param Player The player whose score to set
 * @param Score The new score
 */
void AMinigameBase::SetScore(AChaosCarnivalPlayerState* Player, float Score)
{
	// Scores are locked once the minigame is over, and only players in the minigame can score.
	if (!bIsRunning || !Players.Contains(Player))
	{
		return;
	}

	Scores.Add(Player, Score);
}

/**
 * @param Player The player to check
 * @return The player's score, or 0 if they have none
 */
float AMinigameBase::GetScore(const AChaosCarnivalPlayerState* Player) const
{
	for (const TPair<TObjectPtr<AChaosCarnivalPlayerState>, float>& Entry : Scores)
	{
		if (Entry.Key == Player)
		{
			return Entry.Value;
		}
	}

	return 0.f;
}

/**
 * @param Placement 1 for first place
 * @return The reward for the placement, or an empty reward if there is none
 */
FMinigameReward AMinigameBase::GetRewardForPlacement(int32 Placement) const
{
	const int32 Index = Placement - 1;
	return PlacementRewards.IsValidIndex(Index) ? PlacementRewards[Index] : FMinigameReward();
}

/**
 * Turns the scores into placements, best first. Tied players share a placement (1, 1, 3),
 * and players without a score are placed last.
 */
void AMinigameBase::RecordResults()
{
	Results.Reset();

	for (AChaosCarnivalPlayerState* Player : Players)
	{
		FMinigameResult& Result = Results.AddDefaulted_GetRef();
		Result.Player = Player;
		Result.bHasScore = Scores.Contains(Player);
		Result.Score = GetScore(Player);
	}

	// Best first. Players without a score go after everyone with one.
	Results.StableSort([this](const FMinigameResult& A, const FMinigameResult& B)
	{
		if (A.bHasScore != B.bHasScore)
		{
			return A.bHasScore;
		}

		return bHigherScoreWins ? A.Score > B.Score : A.Score < B.Score;
	});

	for (int32 Index = 0; Index < Results.Num(); Index++)
	{
		FMinigameResult& Result = Results[Index];
		const FMinigameResult* Previous = Index > 0 ? &Results[Index - 1] : nullptr;

		// A tie with the player above shares their placement.
		const bool bTied = Previous
			&& Previous->bHasScore == Result.bHasScore
			&& (!Result.bHasScore || Previous->Score == Result.Score);

		Result.Placement = bTied ? Previous->Placement : Index + 1;

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame result: %d. %s (%s)"),
			Result.Placement,
			Result.Player ? *Result.Player->GetPlayerName() : TEXT("Unknown"),
			Result.bHasScore ? *FString::SanitizeFloat(Result.Score) : TEXT("no score")
		);
	}
}

/**
 * Marks a player as done. Finishes the minigame once every player is done.
 * @param Player The player who is done
 */
void AMinigameBase::MarkPlayerFinished(AChaosCarnivalPlayerState* Player)
{
	if (!bIsRunning || !Players.Contains(Player) || FinishedPlayers.Contains(Player))
	{
		return;
	}

	FinishedPlayers.Add(Player);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%s finished the minigame (%d/%d)."),
		*Player->GetPlayerName(),
		FinishedPlayers.Num(),
		Players.Num()
	);

	if (FinishedPlayers.Num() >= Players.Num())
	{
		FinishMinigame();
	}
}

/**
 * Takes a player who left the game out of the minigame. Finishes the minigame if everyone still in it is done,
 * the same rule as MarkPlayerFinished, or if nobody is left.
 * Also works during the countdown, where nobody can be done yet, so only an empty minigame finishes there.
 * @param Player The player who left
 */
void AMinigameBase::RemovePlayer(AChaosCarnivalPlayerState* Player)
{
	// Also during the countdown, so a minigame everyone left before GO still finishes and goes back to the board.
	if ((!bIsRunning && !bCountingDown) || !Player || !Players.Contains(Player))
	{
		return;
	}

	Players.Remove(Player);
	FinishedPlayers.Remove(Player);
	Scores.Remove(Player);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%s left %s. %d players still playing."),
		*Player->GetPlayerName(),
		*MinigameName.ToString(),
		Players.Num()
	);

	if (Players.IsEmpty() || FinishedPlayers.Num() >= Players.Num())
	{
		FinishMinigame();
	}
}

/**
 * @param Player Player to check
 * @return True if the player has been marked as done
 */
bool AMinigameBase::HasPlayerFinished(const AChaosCarnivalPlayerState* Player) const
{
	return FinishedPlayers.Contains(Player);
}

/**
 * @return The seconds left before the time limit runs out, or 0 if there is none
 */
float AMinigameBase::GetTimeRemaining() const
{
	if (!bIsRunning || !GetWorldTimerManager().IsTimerActive(TimeLimitTimer))
	{
		return 0.f;
	}

	return GetWorldTimerManager().GetTimerRemaining(TimeLimitTimer);
}

/**
 * @return The players taking part in the minigame
 */
TArray<AChaosCarnivalPlayerState*> AMinigameBase::GetPlayers() const
{
	return TArray<AChaosCarnivalPlayerState*>(Players);
}

/**
 * Gets where a player starts in the minigame.
 * @param PlayerIndex The player's position in the player list
 * @return The spawn point in world space
 */
FTransform AMinigameBase::GetSpawnTransform(int32 PlayerIndex) const
{
	if (SpawnPoints.IsValidIndex(PlayerIndex))
	{
		// Spawn points are relative to the minigame actor.
		return SpawnPoints[PlayerIndex] * GetActorTransform();
	}

	// Not enough spawn points: line players up next to the minigame so they don't spawn on top of each other.
	FTransform Fallback = GetActorTransform();
	Fallback.AddToTranslation(GetActorRightVector() * FallbackSpawnSpacing * PlayerIndex);
	return Fallback;
}

/**
 * Called when the minigame starts running, at GO. Empty here, subclasses set up their minigame.
 */
void AMinigameBase::OnMinigameStarted_Implementation()
{
}

/**
 * Called on the server when the countdown before GO starts. Empty here, subclasses get their players ready for GO.
 * @param Seconds How long until GO
 */
void AMinigameBase::OnMinigameCountdownStarted_Implementation(float Seconds)
{
}

/**
 * Called when the minigame finishes. Empty here, subclasses clean up their minigame.
 */
void AMinigameBase::OnMinigameFinished_Implementation()
{
}

/**
 * Stops the countdown and the time limit when the minigame level is unloaded.
 */
void AMinigameBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CountdownTimer);
	GetWorldTimerManager().ClearTimer(TimeLimitTimer);
	Super::EndPlay(EndPlayReason);
}
