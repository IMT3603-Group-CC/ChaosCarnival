#include "MatchWinnerLibrary.h"
#include "Core/ChaosCarnivalGameState.h"

#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/Health/HealthComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

namespace
{
	/**
	 * Compares two players by the ranking rule: still in the match, then Joker Cards, then HP, then Tickets.
	 * @return Below 0 if A ranks above B, above 0 if B ranks above A, 0 if they are tied
	 */
	int32 CompareStandings(const FMatchStanding& A, const FMatchStanding& B)
	{
		if (A.bOut != B.bOut)
		{
			return A.bOut ? 1 : -1;
		}

		if (A.JokerCards != B.JokerCards)
		{
			return B.JokerCards - A.JokerCards;
		}

		if (A.Health != B.Health)
		{
			return B.Health - A.Health;
		}

		return B.Tickets - A.Tickets;
	}
}

/**
 * Ranks every player: still in the match first, then most Joker Cards, most HP and most Tickets.
 * @return Every player's result, best first, leaving out spectators.
 */
TArray<FMatchStanding> UMatchWinnerLibrary::GetMatchStandings(const UObject* WorldContextObject)
{
	TArray<FMatchStanding> Standings;

	const UWorld* World = GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull)
		: nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return Standings;
	}

	const TArray<AChaosCarnivalPlayerState*> InMatch = GetPlayersInMatch(WorldContextObject);

	for (APlayerState* PlayerState : GameState->PlayerArray)
	{
		AChaosCarnivalPlayerState* Player = Cast<AChaosCarnivalPlayerState>(PlayerState);
		if (!Player || Player->IsOnlyASpectator())
		{
			continue;
		}

		FMatchStanding& Standing = Standings.AddDefaulted_GetRef();
		Standing.Player = Player;
		Standing.bOut = !InMatch.Contains(Player);

		if (const UJokerCardComponent* JokerCards = Player->GetJokerCardComponent())
		{
			Standing.JokerCards = JokerCards->GetJokerCards();
		}

		if (const UHealthComponent* Health = Player->GetHealthComponent())
		{
			Standing.Health = Health->GetHealth();
		}

		if (const UTicketComponent* Tickets = Player->GetTicketComponent())
		{
			Standing.Tickets = Tickets->GetTickets();
		}
	}

	// Best first. Players tied on everything stay in board order, so every machine lists them the same way.
	Standings.Sort([](const FMatchStanding& A, const FMatchStanding& B)
	{
		const int32 Compare = CompareStandings(A, B);
		return Compare != 0 ? Compare < 0 : A.Player->BoardPlayerIndex < B.Player->BoardPlayerIndex;
	});

	// A player tied with the one above shares their placement.
	for (int32 Index = 0; Index < Standings.Num(); Index++)
	{
		const bool bTied = Index > 0 && CompareStandings(Standings[Index - 1], Standings[Index]) == 0;
		Standings[Index].Placement = bTied ? Standings[Index - 1].Placement : Index + 1;
	}

	return Standings;
}

/**
 * @return The player ranked first, or nullptr on a tie on Joker Cards, HP and Tickets, or with no players.
 */
AChaosCarnivalPlayerState* UMatchWinnerLibrary::GetMatchWinner(const UObject* WorldContextObject)
{
	const TArray<FMatchStanding> Standings = GetMatchStandings(WorldContextObject);

	if (Standings.IsEmpty() || Standings[0].bOut)
	{
		return nullptr;
	}

	// A second player in 1st place means they are tied on everything.
	if (Standings.Num() > 1 && Standings[1].Placement == 1)
	{
		return nullptr;
	}

	return Standings[0].Player;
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

TArray<AChaosCarnivalPlayerState*> UMatchWinnerLibrary::GetMinigamePlayers(const UObject* WorldContextObject,
	AChaosCarnivalPlayerState** OutUnopposedPlayer)
{
	auto Players = GetPlayersInMatch(WorldContextObject);
	const int32 MatchPlayerCount = Players.Num();
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (const auto* Board = World ? World->GetGameState<AChaosCarnivalGameState>() : nullptr)
	{
		Players.RemoveAll([Round = Board->GetRoundNumber()](const AChaosCarnivalPlayerState* Player)
		{
			return Player->SuspendedRound == Round;
		});
	}
	if (OutUnopposedPlayer)
	{
		*OutUnopposedPlayer = MatchPlayerCount > 1 && Players.Num() == 1 ? Players[0] : nullptr;
	}
	return Players;
}
