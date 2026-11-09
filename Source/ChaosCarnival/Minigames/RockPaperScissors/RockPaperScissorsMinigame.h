#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "RockPaperScissorsMinigame.generated.h"

class AChaosCarnivalPlayerState;
class URockPaperScissorsPlayerComponent;

/**
 * A rock, paper or scissors pick.
 */
UENUM(BlueprintType)
enum class ERockPaperScissorsChoice : uint8
{
	// Not picked yet
	None,
	// Beats scissors
	Rock,
	// Beats rock
	Paper,
	// Beats paper
	Scissors
};

/**
 * A best-of match between two players.
 */
USTRUCT()
struct FRockPaperScissorsMatch
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AChaosCarnivalPlayerState> PlayerA;

	UPROPERTY()
	TObjectPtr<AChaosCarnivalPlayerState> PlayerB;

	/** Throws each player has won. */
	int32 WinsA = 0;
	int32 WinsB = 0;

	/** The current throw's picks. None until the player has picked. */
	ERockPaperScissorsChoice ChoiceA = ERockPaperScissorsChoice::None;
	ERockPaperScissorsChoice ChoiceB = ERockPaperScissorsChoice::None;

	/** The bracket group this match is played in. */
	int32 GroupIndex = 0;
};

/**
 * Players playing for a run of placements, for example the round 1 winners playing for 1st and 2nd.
 */
USTRUCT()
struct FRockPaperScissorsGroup
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<AChaosCarnivalPlayerState>> Players;

	/** The best placement this group plays for. */
	int32 FirstPlacement = 1;
};

/**
 * Rock Paper Scissors, played in 1v1 best-of-3 matches.
 *
 * Every bracket round, the players in each group are paired up. Winners go on to play for the
 * better placements and losers for the worse ones, until every player has a placement.
 * With 4 players: two matches, then a winners final (1st/2nd) and a losers final (3rd/4th).
 * With an odd number of players in a group, one player gets a bye and counts as a winner.
 *
 * Every player picks on their own machine: the minigame adds a URockPaperScissorsPlayerComponent to each
 * player's PlayerController, which shows them a popup (buttons or keys 1-3) and sends their pick back here.
 * A player who hasn't picked when the pick time runs out loses the throw.
 */
UCLASS()
class CHAOSCARNIVAL_API ARockPaperScissorsMinigame : public AMinigameBase
{
	GENERATED_BODY()

public:
	ARockPaperScissorsMinigame();

	/**
	 * Picks rock, paper or scissors for the current throw.
	 *
	 * @param Player The player picking
	 * @param Choice Their pick
	 * @return true if accepted; false if the player isn't in a match, already picked, or it isn't time to pick
	 */
	UFUNCTION(BlueprintCallable, Category = "Rock Paper Scissors")
	bool SubmitChoice(AChaosCarnivalPlayerState* Player, ERockPaperScissorsChoice Choice);

	/** Gets the current bracket round, starting at 1. */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	int32 GetBracketRound() const { return BracketRound; }

	/** Gets how many throws a player must win to win a match. */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	int32 GetThrowsToWin() const { return ThrowsToWin; }

	/**
	 * True if the player is in a match and still has to pick for the current throw.
	 *
	 * @param Player Player to check
	 */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	bool IsWaitingForChoice(const AChaosCarnivalPlayerState* Player) const;

	/** True while the picks of the last throw are being shown. */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	bool IsShowingThrow() const;

	/** Gets the seconds left to pick, or 0 when it isn't time to pick. */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	float GetPickTimeRemaining() const;

	/**
	 * Gets who the player plays this bracket round.
	 *
	 * @param Player Player to check
	 * @return The opponent, or nullptr if the player has a bye or a placement
	 */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	AChaosCarnivalPlayerState* GetOpponent(const AChaosCarnivalPlayerState* Player) const;

	/**
	 * Gets the throws won in the player's match this bracket round.
	 *
	 * @param Player Player to check
	 * @param OutWins Throws the player has won
	 * @param OutOpponentWins Throws their opponent has won
	 */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	void GetMatchScore(const AChaosCarnivalPlayerState* Player, int32& OutWins, int32& OutOpponentWins) const;

	/**
	 * Gets the picks of the player's latest throw. Both are None while picks are still being made,
	 * so the opponent's pick can't be seen early.
	 *
	 * @param Player Player to check
	 * @param OutChoice The player's pick
	 * @param OutOpponentChoice Their opponent's pick
	 */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	void GetLastThrow(const AChaosCarnivalPlayerState* Player, ERockPaperScissorsChoice& OutChoice, ERockPaperScissorsChoice& OutOpponentChoice) const;

	/**
	 * Gets the player's final placement.
	 *
	 * @param Player Player to check
	 * @return 1 for first place, or 0 while the player is still playing
	 */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	int32 GetPlacement(const AChaosCarnivalPlayerState* Player) const;

	/**
	 * Decides a throw. Not picking (None) loses against any pick.
	 *
	 * @return 1 if A wins, -1 if B wins, 0 for a draw (same pick, or neither picked)
	 */
	UFUNCTION(BlueprintPure, Category = "Rock Paper Scissors")
	static int32 CompareChoices(ERockPaperScissorsChoice A, ERockPaperScissorsChoice B);

protected:
	/** Sets up the bracket and starts the first round. */
	virtual void OnMinigameStarted_Implementation() override;

	/** Stops any throw in progress. */
	virtual void OnMinigameFinished_Implementation() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Throws a player must win to win a match. 2 means best of 3. */
	UPROPERTY(EditAnywhere, Category = "Rock Paper Scissors", meta = (ClampMin = "1"))
	int32 ThrowsToWin = 2;

	/** Seconds players get to pick. Anyone who hasn't picked by then loses the throw. */
	UPROPERTY(EditAnywhere, Category = "Rock Paper Scissors", meta = (ClampMin = "1", Units = "s"))
	float PickTime = 30.f;

	/** Seconds the picks are shown before the next throw. */
	UPROPERTY(EditAnywhere, Category = "Rock Paper Scissors", meta = (ClampMin = "0.1", Units = "s"))
	float RevealTime = 1.5f;

	/** Seconds the final placements are shown before the minigame ends. */
	UPROPERTY(EditAnywhere, Category = "Rock Paper Scissors", meta = (ClampMin = "0.1", Units = "s"))
	float ResultsTime = 3.f;

	/** Places players whose group is down to one player, and pairs up everyone else. */
	void StartBracketRound();

	/** Starts a throw in every match that isn't decided yet. */
	void StartThrow();

	/** Compares the picks of every match that isn't decided yet. */
	void ResolveThrow();

	/** Splits each group into winners and losers. */
	void FinishBracketRound();

	/** Ends the minigame once every player has a placement. */
	void FinishBracket();

	/** Gives every player a component that shows them the popup on their own machine. */
	void AddPlayerComponents();
	void RemovePlayerComponents();

	/** Sends every player their current view. Call after anything changes. */
	void RefreshViews();

	FRockPaperScissorsMatch* FindUndecidedMatch(const AChaosCarnivalPlayerState* Player);

	/** Finds the player's match this bracket round, decided or not. */
	const FRockPaperScissorsMatch* FindMatch(const AChaosCarnivalPlayerState* Player) const;
	bool IsMatchDecided(const FRockPaperScissorsMatch& Match) const;
	bool HaveAllPlayersPicked() const;


	/** Groups still playing for their placements. */
	UPROPERTY(Transient)
	TArray<FRockPaperScissorsGroup> Groups;

	/** The matches in the current bracket round. */
	UPROPERTY(Transient)
	TArray<FRockPaperScissorsMatch> Matches;

	/** The final placement of each player who has one. */
	UPROPERTY(Transient)
	TMap<TObjectPtr<AChaosCarnivalPlayerState>, int32> Placements;

	int32 BracketRound = 0;
	bool bWaitingForPicks = false;

	FTimerHandle PickTimer;
	FTimerHandle RevealTimer;
	FTimerHandle FinishTimer;

	/** One per player, on their PlayerController. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<URockPaperScissorsPlayerComponent>> PlayerComponents;
};
