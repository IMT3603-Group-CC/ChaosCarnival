#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "ShrinkingCarouselMinigame.generated.h"

class ACarouselCharacter;
class ACarouselPlatform;
class AChaosCarnivalPlayerState;
class AGameModeBase;
class APlayerController;
class APlayerState;

/**
 * Shrinking Carousel: shove the other players off a spinning carousel whose rings fall away from the outside in.
 *
 * The longer a player stays on, the better they place: the first to fall off is last, and the last one standing wins.
 * Players who fall off at the same moment share a placement, and everyone still standing when time runs out shares 1st.
 *
 * It starts with a countdown, during which nobody can move or shove. The carousel starts spinning at "Go!".
 * The countdown, the time left and the winner are sent to every player's machine for the minigame HUD.
 *
 * Put one in L_ShrinkingCarousel next to the carousel. The players get the carousel character (Pawn Class) at the spawn points.
 * When the level is played on its own, it gives everyone a character and starts by itself, to test it without the board.
 */
UCLASS()
class CHAOSCARNIVAL_API AShrinkingCarouselMinigame : public AMinigameBase
{
	GENERATED_BODY()

public:
	AShrinkingCarouselMinigame();

	/** Gets how many players are still on the carousel. Server only. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	int32 GetPlayersStanding() const;

	/**
	 * True during the carousel's own countdown at the start, while nobody can move or shove. Correct on every machine.
	 * Not called IsCountingDown, because that is the base minigame's countdown before it runs, which the carousel
	 * doesn't use: its countdown runs while the minigame is already running, and RoundLength counts from its start.
	 */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	bool IsCountingDownToGo() const;

	/** Gets the seconds until "Go!", or 0 when the countdown is over or has not started. Correct on every machine. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	float GetCountdownRemaining() const;

	/** Gets the seconds since "Go!", or a negative number before it. Correct on every machine. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	float GetTimeSinceGo() const;

	/** Gets the seconds until time runs out, or -1 when there is no time limit or the minigame has not started. Correct on every machine. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	float GetTimeLeft() const;

	/** Gets the last player standing once they have won, or nullptr. Correct on every machine. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	APlayerState* GetWinner() const { return Winner; }

	/** True once the round's time has run out, while "Time's up!" is shown. Correct on every machine. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	bool IsTimeUp() const { return bTimeUp; }

	/** True once the minigame has finished. Correct on every machine. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	bool IsRoundOver() const { return bRoundOver; }

	/**
	 * True while players can move and shove: after the countdown, until there is a winner, time runs out
	 * or the minigame finishes. Correct on every machine.
	 */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	bool IsPlaying() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	/** When the level is played on its own, gives every player a character as they join and starts the minigame by itself. */
	virtual void BeginPlay() override;

	/** Stops giving characters to players who join. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Gives everyone the survivor score, listens for players falling off, and starts the countdown. */
	virtual void OnMinigameStarted_Implementation() override;

	/** Tells every player's HUD that the round is over, and stops the timers. */
	virtual void OnMinigameFinished_Implementation() override;

	/** How long the countdown at the start is. Nobody can move until it is over. */
	UPROPERTY(EditAnywhere, Category = "Shrinking Carousel", meta = (ClampMin = "0", Units = "s"))
	float CountdownTime = 3.f;

	/**
	 * How long a round lasts, counted from the start of the countdown. 0 means no time limit.
	 * Used instead of the base Time Limit, so "Time's up!" can be shown before the minigame ends.
	 */
	UPROPERTY(EditAnywhere, Category = "Shrinking Carousel", meta = (ClampMin = "0", Units = "s"))
	float RoundLength = 60.f;

	/** How long the winner or "Time's up!" is shown before the minigame ends. */
	UPROPERTY(EditAnywhere, Category = "Shrinking Carousel", meta = (ClampMin = "0", Units = "s"))
	float WinnerShowTime = 2.f;

	/** When the level is played on its own (no Minigame Manager), the minigame starts by itself after this long. */
	UPROPERTY(EditAnywhere, Category = "Shrinking Carousel", meta = (ClampMin = "0", Units = "s"))
	float TestStartDelay = 3.f;

private:
	/** Scores a player who fell off by how long they lasted, and ends the minigame once one player is left. */
	UFUNCTION()
	void HandlePlayerFellOff(ACarouselCharacter* FallenCharacter);

	/** Gives every player in the game a character and starts the minigame with them. Used when the level is played on its own. */
	void StartWithEveryone();

	/**
	 * Gives a player a character no one else has, if they have none yet. Used when the level is played on its own,
	 * where nobody comes from the board with one.
	 */
	void GiveCharacter(AChaosCarnivalPlayerState* Player) const;

	/** A player joined while the level is played on its own: gives them a character before their pawn is spawned. */
	void HandlePlayerJoined(AGameModeBase* GameMode, APlayerController* NewPlayer);

	/** Listens for players joining while the level is played on its own. */
	FDelegateHandle PlayerJoinedHandle;

	/** Ends the countdown: starts the carousel. Players can move from now on. */
	void Go();

	/** The round's time has run out: shows "Time's up!", then ends the minigame. Everyone still standing shares 1st. */
	void TimeUp();

	/** The carousel in this minigame's level, or nullptr if there is none. */
	ACarouselPlatform* FindCarousel() const;

	/** The server's clock, the same on every machine. */
	double GetServerTime() const;

	/** When the minigame started, in game time. */
	double StartTime = 0.0;

	/** When the round was decided (a winner, or time up), in game time. Players who fall at that same moment still count. */
	double WinnerDecidedTime = 0.0;

	/** When the countdown ends and players can move, in server time. Below 0 until the minigame starts. */
	UPROPERTY(ReplicatedUsing = OnRep_GoTime)
	double GoTime = -1.0;

	/** Starts the barker's countdown on this machine, so its "GO!" comes when players can move. */
	UFUNCTION()
	void OnRep_GoTime();

	/** When time runs out, in server time. Below 0 when there is no time limit or the minigame has not started. */
	UPROPERTY(Replicated)
	double EndTime = -1.0;

	/** The last player standing, once they have won. */
	UPROPERTY(Replicated)
	TObjectPtr<APlayerState> Winner;

	/** Set when the round's time runs out. */
	UPROPERTY(Replicated)
	bool bTimeUp = false;

	/** Set when the minigame has finished. */
	UPROPERTY(Replicated)
	bool bRoundOver = false;

	FTimerHandle GoTimer;
	FTimerHandle TimeUpTimer;

	/** Ends the minigame a moment after the round is decided, by a winner or by time running out. */
	FTimerHandle WinnerTimer;

	FTimerHandle TestStartTimer;
};
