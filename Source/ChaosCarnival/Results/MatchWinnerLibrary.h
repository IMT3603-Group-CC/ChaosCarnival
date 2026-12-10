#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MatchWinnerLibrary.generated.h"

class AChaosCarnivalPlayerState;

/**
 * One player's result at the end of the match, for the results show and the stats menu.
 */
USTRUCT(BlueprintType)
struct FMatchStanding
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Match Winner")
	TObjectPtr<AChaosCarnivalPlayerState> Player = nullptr;

	/** 1 for the winner. Players tied on Joker Cards, HP and Tickets share a placement. */
	UPROPERTY(BlueprintReadOnly, Category = "Match Winner")
	int32 Placement = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Match Winner")
	int32 JokerCards = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Match Winner")
	int32 Health = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Match Winner")
	int32 Tickets = 0;

	/** True if the player was eliminated or died. They are placed after everyone still in the match. */
	UPROPERTY(BlueprintReadOnly, Category = "Match Winner")
	bool bOut = false;
};

/**
 * Works out who won the match (the whole board game, not a minigame):
 * most Joker Cards, then most HP, then most Tickets.
 */
UCLASS()
class CHAOSCARNIVAL_API UMatchWinnerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Gets every player's result, best first: most Joker Cards, then most HP, then most Tickets.
	 * Eliminated players are placed after everyone still in the match. Spectators are left out.
	 * Works on every machine, since Joker Cards, HP and Tickets are sent to all players.
	 *
	 * @return The standings, or an empty array if there are no players
	 */
	UFUNCTION(BlueprintPure, Category = "Match Winner", meta = (WorldContext = "WorldContextObject"))
	static TArray<FMatchStanding> GetMatchStandings(const UObject* WorldContextObject);

	/**
	 * Gets the winner of the match: most Joker Cards, then most HP, then most Tickets.
	 * Eliminated players and spectators can't win.
	 *
	 * @return The winner, or nullptr if players are tied on all three or there are no players
	 */
	UFUNCTION(BlueprintPure, Category = "Match Winner", meta = (WorldContext = "WorldContextObject"))
	static AChaosCarnivalPlayerState* GetMatchWinner(const UObject* WorldContextObject);

	/**
	 * Gets every player still in the match. Eliminated players and spectators are left out.
	 * Also used by the minigames to pick who plays.
	 *
	 * @return The players in the match, or an empty array if there are none
	 */
	UFUNCTION(BlueprintPure, Category = "Match Winner", meta = (WorldContext = "WorldContextObject"))
	static TArray<AChaosCarnivalPlayerState*> GetPlayersInMatch(const UObject* WorldContextObject);

	/** Eligible players this round. OutUnopposedPlayer identifies the sole player left eligible by suspensions. */
	static TArray<AChaosCarnivalPlayerState*> GetMinigamePlayers(const UObject* WorldContextObject,
		AChaosCarnivalPlayerState** OutUnopposedPlayer = nullptr);
};
