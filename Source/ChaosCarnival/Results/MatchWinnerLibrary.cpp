#include "MatchWinnerLibrary.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/Health/HealthComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

/**
 * @return The player with the most Joker Cards, or nullptr on an unbroken tie or with no players.
 */
AChaosCarnivalPlayerState* UMatchWinnerLibrary::GetJokerCardWinner(const UObject* WorldContextObject)
{
	const TArray<AChaosCarnivalPlayerState*> Leaders = GetPlayersWithMostJokerCards(WorldContextObject);

	if (Leaders.Num() == 1)
	{
		return Leaders[0];
	}

	if (Leaders.Num() > 1)
	{
		return BreakJokerCardTie(Leaders);
	}

	return nullptr;
}

/**
 * @return True if two or more players have the same, highest number of Joker Cards.
 */
bool UMatchWinnerLibrary::IsJokerCardTie(const UObject* WorldContextObject)
{
	return GetPlayersWithMostJokerCards(WorldContextObject).Num() > 1;
}

/**
 * Placeholder: the tie-break rule has not been decided yet (GDD 2.4), so a tie has no winner.
 * Put the rule here once it is decided. GetJokerCardWinner and the results screen will then use it.
 */
AChaosCarnivalPlayerState* UMatchWinnerLibrary::BreakJokerCardTie(const TArray<AChaosCarnivalPlayerState*>& TiedPlayers)
{
	return nullptr;
}

/**
 * @return Every player tied for the most Joker Cards, leaving out eliminated players and spectators.
 */
TArray<AChaosCarnivalPlayerState*> UMatchWinnerLibrary::GetPlayersWithMostJokerCards(const UObject* WorldContextObject)
{
	TArray<AChaosCarnivalPlayerState*> Leaders;
	int32 MostJokerCards = 0;

	// Eliminated players are out of the match and can't win.
	for (AChaosCarnivalPlayerState* Player : GetPlayersInMatch(WorldContextObject))
	{
		const UJokerCardComponent* JokerCards = Player->GetJokerCardComponent();
		const int32 Count = JokerCards ? JokerCards->GetJokerCards() : 0;

		if (Leaders.IsEmpty() || Count > MostJokerCards)
		{
			// New leader
			MostJokerCards = Count;
			Leaders.Reset();
			Leaders.Add(Player);
		}
		else if (Count == MostJokerCards)
		{
			// Tied with the current leader
			Leaders.Add(Player);
		}
	}

	return Leaders;
}

/**
 * A player is out of the match if the TurnManager eliminated them (it marks them as a spectator),
 * if they died, or if they only joined to watch.
 * @return Every player still in the match, leaving out eliminated players and spectators.
 */
TArray<AChaosCarnivalPlayerState*> UMatchWinnerLibrary::GetPlayersInMatch(const UObject* WorldContextObject)
{
	TArray<AChaosCarnivalPlayerState*> Players;

	const UWorld* World = GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull)
		: nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return Players;
	}

	for (APlayerState* PlayerState : GameState->PlayerArray)
	{
		AChaosCarnivalPlayerState* Player = Cast<AChaosCarnivalPlayerState>(PlayerState);
		if (!Player || Player->IsOnlyASpectator())
		{
			continue;
		}

		// ATurnManager::EliminatePlayer marks eliminated players as spectators, whatever the cause.
		if (Player->IsSpectator())
		{
			continue;
		}

		const UHealthComponent* Health = Player->GetHealthComponent();
		if (Health && Health->IsDead())
		{
			continue;
		}

		Players.Add(Player);
	}

	return Players;
}
