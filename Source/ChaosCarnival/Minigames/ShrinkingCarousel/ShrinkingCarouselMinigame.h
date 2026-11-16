#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "ShrinkingCarouselMinigame.generated.h"

class ACarouselCharacter;
class ACarouselPlatform;

/**
 * Shrinking Carousel: shove the other players off a spinning carousel whose rings fall away from the outside in.
 *
 * The longer a player stays on, the better they place: the first to fall off is last, and the last one standing wins.
 * Players who fall off at the same moment share a placement, and everyone still standing when time runs out shares 1st.
 *
 * Put one in L_ShrinkingCarousel next to the carousel. The players get the carousel character (Pawn Class) at the spawn points.
 * When the level is played on its own, it starts by itself with everyone, to test it without the board.
 */
UCLASS()
class CHAOSCARNIVAL_API AShrinkingCarouselMinigame : public AMinigameBase
{
	GENERATED_BODY()

public:
	AShrinkingCarouselMinigame();

	/** Gets how many players are still on the carousel. */
	UFUNCTION(BlueprintPure, Category = "Shrinking Carousel")
	int32 GetPlayersStanding() const;

protected:
	/** Starts the minigame by itself when the level is played on its own. */
	virtual void BeginPlay() override;

	/** Gives everyone the survivor score, listens for players falling off, and starts the carousel. */
	virtual void OnMinigameStarted_Implementation() override;

	/** How long to wait after the last player is left standing before the minigame ends, so everyone sees who won. */
	UPROPERTY(EditAnywhere, Category = "Shrinking Carousel", meta = (ClampMin = "0", Units = "s"))
	float WinnerShowTime = 2.f;

	/** When the level is played on its own (no Minigame Manager), the minigame starts by itself after this long. */
	UPROPERTY(EditAnywhere, Category = "Shrinking Carousel", meta = (ClampMin = "0", Units = "s"))
	float TestStartDelay = 3.f;

private:
	/** Scores a player who fell off by how long they lasted, and ends the minigame once one player is left. */
	UFUNCTION()
	void HandlePlayerFellOff(ACarouselCharacter* FallenCharacter);

	/** Starts the minigame with every player in the game. Used when the level is played on its own. */
	void StartWithEveryone();

	/** The carousel in this minigame's level, or nullptr if there is none. */
	ACarouselPlatform* FindCarousel() const;

	/** When the minigame started, in game time. */
	double StartTime = 0.0;

	/** When the last player was left standing, in game time. Players who fall at that same moment tie with them. */
	double WinnerDecidedTime = 0.0;

	FTimerHandle WinnerTimer;
	FTimerHandle TestStartTimer;
};
