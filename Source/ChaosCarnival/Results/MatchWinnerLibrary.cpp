#include "MatchWinnerLibrary.h"

#include "PlayerState/ChaosCarnivalPlayerState.h"
#include "PlayerResources/JokerCardComponent.h"
#include "Health/HealthComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

/**
 * @return The only player with the most Joker Cards, or nullptr on a tie or with no players.
 */
AChaosCarnivalPlayerState* UMatchWinnerLibrary::GetJokerCardWinner(const UObject* WorldContextObject)
{
	const TArray<AChaosCarnivalPlayerState*> Leaders = GetPlayersWithMostJokerCards(WorldContextObject);
	return Leaders.Num() == 1 ? Leaders[0] : nullptr;
}

/**
 * @return Every player tied for the most Joker Cards, leaving out eliminated players and spectators.
 */
TArray<AChaosCarnivalPlayerState*> UMatchWinnerLibrary::GetPlayersWithMostJokerCards(const UObject* WorldContextObject)
{
	TArray<AChaosCarnivalPlayerState*> Leaders;

	const UWorld* World = GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull)
		: nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return Leaders;
	}

	int32 MostJokerCards = 0;

	for (APlayerState* PlayerState : GameState->PlayerArray)
	{
		AChaosCarnivalPlayerState* Player = Cast<AChaosCarnivalPlayerState>(PlayerState);
		if (!Player || Player->IsOnlyASpectator())
		{
			continue;
		}

		// Eliminated players are out of the match and can't win.
		const UHealthComponent* Health = Player->GetHealthComponent();
		if (Health && Health->IsDead())
		{
			continue;
		}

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
