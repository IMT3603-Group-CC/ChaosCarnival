#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "Minigames/Rollercoaster/RollercoasterPlayerComponent.h"
#include "RollercoasterMinigame.generated.h"

class AChaosCarnivalPlayerState;
class ARollercoasterCart;
class URollercoasterPlayerComponent;

/**
 * Scream Coaster: every player rides the rollercoaster, and whoever screams the loudest wins.
 *
 * When the minigame starts, every player's pawn is seated in the cart and the ride starts after a countdown.
 * The minigame adds a URollercoasterPlayerComponent to each player's PlayerController, which listens to their
 * microphone on their own machine and sends how loud they are to the server a few times per second.
 * While the cart is moving, the server adds each player's loudness to their score every frame, weighted by
 * where the cart is: screaming on the way down gains points, screaming on the way up loses them (but less
 * than a drop gains, so losing 10 points takes longer than gaining 10). The minigame ends when the cart
 * reaches the end of the track.
 *
 * Place it in the rollercoaster level and pick its Cart. Turn off Auto Start on the cart; the minigame starts the ride.
 */
UCLASS()
class CHAOSCARNIVAL_API ARollercoasterMinigame : public AMinigameBase
{
	GENERATED_BODY()

public:
	ARollercoasterMinigame();

	/**
	 * Server only: records how loud a player is right now. Called from their player component.
	 *
	 * @param Player The player
	 * @param Loudness How loud they are, from 0 to 1
	 */
	void ReportLoudness(AChaosCarnivalPlayerState* Player, float Loudness);

	/**
	 * Gets the last loudness a player reported, from 0 to 1.
	 *
	 * @param Player The player
	 */
	float GetReportedLoudness(const AChaosCarnivalPlayerState* Player) const;

	/**
	 * Freezes a pawn for riding in the cart, or lets it move again.
	 * While riding it can't walk or collide, and doesn't turn to face where its controller looks,
	 * so it tilts and turns with the cart. Unfreezing puts the class defaults back.
	 * Must run on the server and on the player's own machine, which both move the pawn.
	 *
	 * @param Pawn The pawn
	 * @param bRiding true to freeze it for riding, false to let it move again
	 */
	static void SetPawnRiding(APawn* Pawn, bool bRiding);

	/** Gets the kind of track the cart is on right now. Level when not riding. */
	ERollercoasterSection GetCurrentSection() const;

	/**
	 * Gets what screaming is worth on a kind of track: how many times PointsPerSecond a full-loudness scream
	 * earns. Negative on climbs.
	 *
	 * @param Section The kind of track
	 */
	float GetSectionWeight(ERollercoasterSection Section) const;

	/** Gets the cart the players ride in. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	ARollercoasterCart* GetCart() const { return Cart; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	virtual void OnMinigameStarted_Implementation() override;
	virtual void OnMinigameFinished_Implementation() override;

	/** The cart the players ride in. */
	UPROPERTY(EditInstanceOnly, Category = "Rollercoaster")
	TObjectPtr<ARollercoasterCart> Cart;

	/** Seconds between the players being seated and the cart starting to move. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster", meta = (ClampMin = "0", Units = "s"))
	float CountdownTime = 3.f;

	/** Points per second of screaming at full loudness on a drop. The other sections are a share of this. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster", meta = (ClampMin = "0"))
	float PointsPerSecond = 100.f;

	/**
	 * How steep the track must be to count as a climb or a drop: the up part of the track's direction,
	 * from 0 (level) to 1 (vertical). 0.1 is about 6 degrees. Anything flatter is Level.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Scoring", meta = (ClampMin = "0", ClampMax = "1"))
	float SlopeThreshold = 0.1f;

	/** Share of PointsPerSecond gained by screaming on a drop. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Scoring", meta = (ClampMin = "0"))
	float DropWeight = 1.f;

	/** Share of PointsPerSecond gained by screaming on a flat stretch. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Scoring", meta = (ClampMin = "0"))
	float LevelWeight = 0.25f;

	/**
	 * Share of PointsPerSecond LOST by screaming on a climb. Keep it below DropWeight so a slip on the way up
	 * costs less than a good scream on the way down earns.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Scoring", meta = (ClampMin = "0"))
	float ClimbPenaltyWeight = 0.4f;

	/**
	 * Starts the minigame by itself with every player in the level, when the game starts.
	 * For trying it out in its own level; on the board the MinigameManager starts it.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Testing")
	bool bStartOnBeginPlay = false;

	/**
	 * A test start waits until no new player has joined for this long and every player has a pawn,
	 * so players joining a moment after the host (as in multiplayer PIE) are included.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Testing", meta = (EditCondition = "bStartOnBeginPlay", ClampMin = "0", Units = "s"))
	float TestStartDelay = 2.f;

private:
	/** Checks whether everyone has joined, and starts the minigame with every player in the match once they have (testing). */
	void TryStartForTesting();

	/** Players seen at the last test-start check, and how long that number has stayed the same. */
	int32 TestPlayerCount = 0;
	float TestStableTime = 0.f;

	/** How long the test start has waited for players without a pawn, to warn about it once. */
	float TestNoPawnTime = 0.f;
	bool bWarnedNoPawn = false;

	/** Called when the cart reaches the end of the track. */
	UFUNCTION()
	void HandleRideFinished(ARollercoasterCart* FinishedCart);

	/** Attaches every player's pawn to a seat in the cart and stops them walking. */
	void SeatPlayers();

	/** Detaches the pawns from the cart and lets them walk again. */
	void UnseatPlayers();

	void AddPlayerComponents();
	void RemovePlayerComponents();

	/** Sends every player the current loudness and scores. */
	void RefreshViews();

	/** Stops the timers and lets go of the cart and the players. Safe to call more than once. */
	void Cleanup();

	/** The players' components, which listen to their mics and show the loudness bars. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<URollercoasterPlayerComponent>> PlayerComponents;

	/** The pawns seated in the cart. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> SeatedPawns;

	/** Each player's last reported loudness, from 0 to 1. */
	UPROPERTY(Transient)
	TMap<TObjectPtr<AChaosCarnivalPlayerState>, float> Loudness;

	FTimerHandle ViewTimer;
	FTimerHandle SafetyTimer;
	FTimerHandle TestStartTimer;
};
