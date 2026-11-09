#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MatchWinnerLibrary.generated.h"

class AChaosCarnivalPlayerState;

/**
 * Works out who won the match.
 */
UCLASS()
class CHAOSCARNIVAL_API UMatchWinnerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Gets the player with the most Joker Cards, the winner when the match reaches its round limit.
	 * Eliminated players and spectators can't win.
	 *
	 * @return The winner, or nullptr if the tie-break can't separate tied players (no rule yet) or there are no players
	 */
	UFUNCTION(BlueprintPure, Category = "Match Winner", meta = (WorldContext = "WorldContextObject"))
	static AChaosCarnivalPlayerState* GetJokerCardWinner(const UObject* WorldContextObject);

	/**
	 * True if two or more players are tied for the most Joker Cards.
	 * There is no tie-break rule yet, so a tie means the match has no single winner.
	 */
	UFUNCTION(BlueprintPure, Category = "Match Winner", meta = (WorldContext = "WorldContextObject"))
	static bool IsJokerCardTie(const UObject* WorldContextObject);

	/**
	 * Gets every player tied for the most Joker Cards. More than one player means a tie.
	 * Eliminated players and spectators are left out.
	 *
	 * @return The players with the most Joker Cards, or an empty array if there are no players
	 */
	UFUNCTION(BlueprintPure, Category = "Match Winner", meta = (WorldContext = "WorldContextObject"))
	static TArray<AChaosCarnivalPlayerState*> GetPlayersWithMostJokerCards(const UObject* WorldContextObject);

	/**
	 * Gets every player still in the match. Eliminated players and spectators are left out.
	 *
	 * @return The players in the match, or an empty array if there are none
	 */
	UFUNCTION(BlueprintPure, Category = "Match Winner", meta = (WorldContext = "WorldContextObject"))
	static TArray<AChaosCarnivalPlayerState*> GetPlayersInMatch(const UObject* WorldContextObject);

private:
	/**
	 * Placeholder for the tie-break rule, which has not been decided yet.
	 *
	 * @param TiedPlayers The players tied for the most Joker Cards
	 * @return The player who wins the tie-break, or nullptr while there is no rule (the match ends in a tie)
	 */
	static AChaosCarnivalPlayerState* BreakJokerCardTie(const TArray<AChaosCarnivalPlayerState*>& TiedPlayers);
};
