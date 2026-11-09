#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "RockPaperScissorsMinigame.generated.h"

class AChaosCarnivalPlayerState;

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
 * Players on this machine pick with SubmitChoice. Everyone else gets a random pick, and so does
 * anyone who hasn't picked when the pick time runs out.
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

	/** Seconds players get to pick. Anyone who hasn't picked by then gets a random pick. */
	UPROPERTY(EditAnywhere, Category = "Rock Paper Scissors", meta = (ClampMin = "1", Units = "s"))
	float PickTime = 5.f;

	/** Seconds the picks are shown before the next throw. */
	UPROPERTY(EditAnywhere, Category = "Rock Paper Scissors", meta = (ClampMin = "0.1", Units = "s"))
	float RevealTime = 1.5f;

	/** Places players whose group is down to one player, and pairs up everyone else. */
	void StartBracketRound();

	/** Starts a throw in every match that isn't decided yet. */
	void StartThrow();

	/** Compares the picks of every match that isn't decided yet. */
	void ResolveThrow();

	/** Splits each group into winners and losers. */
	void FinishBracketRound();

	FRockPaperScissorsMatch* FindUndecidedMatch(const AChaosCarnivalPlayerState* Player);
	bool IsMatchDecided(const FRockPaperScissorsMatch& Match) const;
	bool HaveAllPlayersPicked() const;

	/** True if the player is on this machine, so they can pick themselves. */
	static bool CanPickThemselves(const AChaosCarnivalPlayerState* Player);
	static ERockPaperScissorsChoice GetRandomChoice();

	/** @return 1 if A beats B, -1 if B beats A, 0 for a draw */
	static int32 CompareChoices(ERockPaperScissorsChoice A, ERockPaperScissorsChoice B);

	/** Groups still playing for their placements. */
	UPROPERTY(Transient)
	TArray<FRockPaperScissorsGroup> Groups;

	/** The matches in the current bracket round. */
	UPROPERTY(Transient)
	TArray<FRockPaperScissorsMatch> Matches;

	int32 BracketRound = 0;
	bool bWaitingForPicks = false;

	FTimerHandle PickTimer;
	FTimerHandle RevealTimer;
};
