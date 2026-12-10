#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Minigames/MinigameTypes.h"
#include "MinigameBase.generated.h"

class AChaosCarnivalPlayerState;
class APawn;
class USceneComponent;
class UTexture2D;

/**
 * Delegate fired once when a minigame finishes.
 *
 * @param Minigame The minigame that finished
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FMinigameFinished,
	AMinigameBase*,
	Minigame
);

/**
 * Delegate fired on the server when a minigame's countdown before GO starts.
 *
 * @param Seconds How long until GO
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FMinigameCountdownStarted,
	float,
	Seconds
);

/**
 * Common functionality shared by every minigame.
 *
 * Each minigame is its own level with one actor of a subclass of this in it (C++ or Blueprint).
 * The minigame is told which players take part through StartMinigame. If StartCountdownTime is above 0, a countdown
 * runs first: OnMinigameCountdownStarted is called and OnCountdownStarted fires on the server, so a countdown clock
 * in the level can show 3, 2, 1, GO! During the countdown the minigame is not running yet, so scores don't count and
 * the time limit waits. At GO, or straight away without a countdown, the minigame starts running: the time limit
 * starts and the minigame sets itself up in OnMinigameStarted.
 * It finishes when the time limit runs out, when every player is marked as finished, or when FinishMinigame is called.
 * While it runs, it records each player's score with AddScore or SetScore. When it finishes, the scores
 * are turned into placements, available from GetResults.
 *
 * Minigames must not damage players through the HealthComponent on their PlayerState.
 * That health belongs to the board, and dying there eliminates the player from the whole match.
 */
UCLASS(Abstract, Blueprintable)
class CHAOSCARNIVAL_API AMinigameBase : public AActor
{
	GENERATED_BODY()

public:
	AMinigameBase();

	/**
	 * Starts the minigame with the given players: after the countdown if StartCountdownTime is above 0,
	 * otherwise straight away. Rejected while the minigame is counting down or running.
	 *
	 * @param InPlayers The players taking part
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	void StartMinigame(const TArray<AChaosCarnivalPlayerState*>& InPlayers);

	/**
	 * Ends the minigame, for example when its goal is reached. Also ends it during the countdown, before GO.
	 * Does nothing if it is neither counting down nor running.
	 * Also called when the time limit runs out or every player has finished.
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	void FinishMinigame();

	/**
	 * Marks a player as done, for example when they cross the finish line. Only works while the minigame is running,
	 * not during the countdown. The minigame finishes once every player is done.
	 *
	 * @param Player The player who is done
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	void MarkPlayerFinished(AChaosCarnivalPlayerState* Player);

	/**
	 * Takes a player who left the game out of the minigame: they get no result, and nobody waits for them.
	 * Also works during the countdown.
	 * The minigame finishes if every player still in it is done, or nobody is left.
	 *
	 * @param Player The player who left
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	void RemovePlayer(AChaosCarnivalPlayerState* Player);

	/**
	 * True if the player has been marked as done.
	 *
	 * @param Player Player to check
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	bool HasPlayerFinished(const AChaosCarnivalPlayerState* Player) const;

	/**
	 * Gets the seconds left before the time limit runs out, or 0 if there is no time limit or the minigame is not
	 * running, which includes the countdown.
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	float GetTimeRemaining() const;

	/**
	 * Adds to a player's score. Only works while the minigame is running.
	 *
	 * @param Player The player to give points to
	 * @param Amount The points to add (can be negative)
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	void AddScore(AChaosCarnivalPlayerState* Player, float Amount);

	/**
	 * Sets a player's score, for example their time in a race. Only works while the minigame is running.
	 *
	 * @param Player The player whose score to set
	 * @param Score The new score
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	void SetScore(AChaosCarnivalPlayerState* Player, float Score);

	/**
	 * Gets a player's score.
	 *
	 * @param Player The player to check
	 * @return The player's score, or 0 if they have none
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	float GetScore(const AChaosCarnivalPlayerState* Player) const;

	/**
	 * Gets every player's result, best placement first. Empty until the minigame has finished.
	 * Players without a score are placed last.
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	TArray<FMinigameResult> GetResults() const { return Results; }

	/**
	 * Gets the reward for a placement.
	 *
	 * @param Placement 1 for first place
	 * @return The reward, or nothing if there is no reward for that placement
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FMinigameReward GetRewardForPlacement(int32 Placement) const;

	/** Fired once when the minigame finishes. The MinigameManager listens for this. */
	UPROPERTY(BlueprintAssignable, Category = "Minigame")
	FMinigameFinished OnFinished;

	/**
	 * Fired on the server when the countdown before GO starts. A countdown clock in the level binds to this
	 * to show 3, 2, 1, GO! on every machine.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Minigame")
	FMinigameCountdownStarted OnCountdownStarted;

	/** Gets the players taking part in the minigame. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	TArray<AChaosCarnivalPlayerState*> GetPlayers() const;

	/** True while the minigame is being played. False during the countdown before GO. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	bool IsRunning() const { return bIsRunning; }

	/**
	 * True during the countdown before GO: the players are set, but the minigame is not running yet.
	 * Only correct on the server, because it is not sent to clients.
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	bool IsCountingDown() const { return bCountingDown; }

	/** Gets the name shown to players. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FText GetMinigameName() const { return MinigameName; }

	/** Gets the short introduction shown to players before the minigame starts. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FText GetIntro() const { return Intro; }

	/** Gets the controls shown to players, one control per line. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FText GetControls() const { return Controls; }

	/** Gets how to play: the rules and how to win. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FText GetInstructions() const { return Instructions; }

	/** Gets the picture shown on the ready-up screen, or nullptr if none is set. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	UTexture2D* GetPreviewImage() const { return PreviewImage; }

	/** Gets the pawn players control in this minigame, or nothing to use the GameMode's default pawn. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	TSubclassOf<APawn> GetPawnClass() const { return PawnClass; }

	/**
	 * Gets where a player starts in the minigame.
	 *
	 * @param PlayerIndex The player's position in the player list
	 * @return The spawn point in world space, or a spot in a row next to the minigame if there are not enough spawn points
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	virtual FTransform GetSpawnTransform(int32 PlayerIndex) const;

protected:
	/**
	 * Called when the minigame starts running: at GO after the countdown, or straight from StartMinigame without one.
	 * The players are set and the time limit counts from here. Override it to set up the minigame.
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "Minigame")
	void OnMinigameStarted();
	virtual void OnMinigameStarted_Implementation();

	/**
	 * Called on the server when the countdown before GO starts, just before OnCountdownStarted fires.
	 * The players are set, but the minigame is not running yet. Override it to get the players ready for GO,
	 * for example to start the barker's countdown on their machines. Not called without a countdown.
	 *
	 * @param Seconds How long until GO
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "Minigame")
	void OnMinigameCountdownStarted(float Seconds);
	virtual void OnMinigameCountdownStarted_Implementation(float Seconds);

	/**
	 * Called when the minigame finishes. Override it to clean up the minigame.
	 * Also called when it is finished during the countdown, so OnMinigameStarted may not have run.
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "Minigame")
	void OnMinigameFinished();
	virtual void OnMinigameFinished_Implementation();

	/** Stops the countdown and the time limit when the minigame level is unloaded. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Settings. Protected so C++ minigames can set their own defaults in their constructor.

	/** The name shown to players. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	FText MinigameName;

	/** A sentence or two that sets the scene, shown on the ready-up screen. */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (MultiLine = true))
	FText Intro;

	/** The controls, one per line, e.g. "WASD: run". Shown on the ready-up screen. */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (MultiLine = true))
	FText Controls;

	/** How to play: the rules and how to win. Shown on the ready-up screen. */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (MultiLine = true))
	FText Instructions;

	/** A picture of the minigame, shown on the ready-up screen before it starts. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	TObjectPtr<UTexture2D> PreviewImage;

	/** The pawn players control in this minigame. Leave empty to use the GameMode's default pawn. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	TSubclassOf<APawn> PawnClass;

	/** How long the minigame lasts, in seconds, counted from GO. 0 means no time limit. */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (ClampMin = "0", Units = "s"))
	float TimeLimit = 30.f;

	/**
	 * How long the 3, 2, 1 countdown before GO lasts, in seconds. 0 means no countdown: the minigame runs straight away.
	 * During the countdown the minigame is not running: scores don't count, the time limit waits and OnMinigameStarted
	 * is only called at GO. Place a countdown clock in the level to show it to the players.
	 */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (ClampMin = "0", Units = "s"))
	float StartCountdownTime = 0.f;

	/**
	 * What each placement gets: the first entry is for 1st place, the second for 2nd, and so on. Placements past the end get nothing.
	 * By default 1st to 4th place get 10, 5, 3 and 1 Tickets, and 1st place also gets a Joker Card.
	 */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	TArray<FMinigameReward> PlacementRewards;

	/** True if the highest score wins. Turn off when the lowest score wins, for example the fastest time. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	bool bHigherScoreWins = true;

	/** Where players start, relative to this actor. Drag them in the viewport. */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (MakeEditWidget))
	TArray<FTransform> SpawnPoints;

private:
	UPROPERTY(VisibleAnywhere, Category = "Minigame")
	TObjectPtr<USceneComponent> Root;

	/** The players taking part. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Minigame")
	TArray<TObjectPtr<AChaosCarnivalPlayerState>> Players;

	/** The players who are done. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Minigame")
	TArray<TObjectPtr<AChaosCarnivalPlayerState>> FinishedPlayers;

	/** Each player's score. Players who never got a score are not in here. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Minigame")
	TMap<TObjectPtr<AChaosCarnivalPlayerState>, float> Scores;

	/** The placements, filled in when the minigame finishes. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Minigame")
	TArray<FMinigameResult> Results;

	/** Turns the scores into placements and logs them. */
	void RecordResults();

	/**
	 * Starts the minigame running: starts the time limit and calls OnMinigameStarted.
	 * Called at GO after the countdown, or straight from StartMinigame without one.
	 */
	void StartRunning();

	bool bIsRunning = false;

	/** True from StartMinigame until GO while there is a countdown. The minigame is not running yet. */
	bool bCountingDown = false;

	FTimerHandle TimeLimitTimer;

	/** Ends the countdown at GO. */
	FTimerHandle CountdownTimer;
};
