#include "MinigameBase.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Engine/World.h"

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

	// Tokens use the board ticket balance.
	for (const int32 Tickets : {10, 7, 4, 0})
	{
		PlacementRewards.AddDefaulted_GetRef().Tickets = Tickets;
	}

	// The winner of every minigame also gets a Joker Card (team decision).
	PlacementRewards[0].JokerCards = 1;
}

/**
 * Starts the minigame with the given players.
 * @param InPlayers The players taking part
 */
void AMinigameBase::StartMinigame(const TArray<AChaosCarnivalPlayerState*>& InPlayers)
{
	if (bIsRunning)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: %s is already running."),
			*MinigameName.ToString()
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
 * Marks the run finished before awarding rewards so repeated finish calls cannot pay players twice.
 */
void AMinigameBase::FinishMinigame()
{
	if (!bIsRunning)
	{
		return;
	}

	bIsRunning = false;
	GetWorldTimerManager().ClearTimer(TimeLimitTimer);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Minigame %s finished."),
		*MinigameName.ToString()
	);

	RecordResults();

	if (HasAuthority())
	{
		TArray<FMinigameStanding> Standings;
		for (const FMinigameResult& Result : Results)
		{
			if (!IsValid(Result.Player)) continue;
			const FMinigameReward Reward = GetRewardForPlacement(Result.Placement);
			Result.Player->GetTicketComponent()->AddTickets(Reward.Tickets);
			Result.Player->GetJokerCardComponent()->AddJokerCards(Reward.JokerCards);
			FMinigameStanding& Row = Standings.AddDefaulted_GetRef();
			Row.Name = Result.Player->GetPlayerName();
			Row.Place = Result.Placement;
			Row.Reward = Reward;
		}
		if (!Standings.IsEmpty())
		{
			for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			{
				if (auto* Controller = Cast<AChaosCarnivalPlayerController>(It->Get()))
					Controller->ClientShowMinigameResults(MinigameName, Standings);
			}
		}
	}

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
 * Turns the scores into placements, best first. Equal scores share a placement,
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
		Result.Placement = Index + 1;
		if (Index > 0)
		{
			const FMinigameResult& Above = Results[Index - 1];
			if (Result.bHasScore == Above.bHasScore && Result.Score == Above.Score)
			{
				Result.Placement = Above.Placement;
			}
		}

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
 * @param Player The player who left
 */
void AMinigameBase::RemovePlayer(AChaosCarnivalPlayerState* Player)
{
	if (!bIsRunning || !Player || !Players.Contains(Player))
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
 * Called when the minigame starts. Empty here, subclasses set up their minigame.
 */
void AMinigameBase::OnMinigameStarted_Implementation()
{
}

/**
 * Called when the minigame finishes. Empty here, subclasses clean up their minigame.
 */
void AMinigameBase::OnMinigameFinished_Implementation()
{
}

void AMinigameBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(TimeLimitTimer);
	Super::EndPlay(EndPlayReason);
}
