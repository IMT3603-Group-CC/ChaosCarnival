#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/TimerHandle.h"
#include "EndShowSubsystem.generated.h"

class AGameStateBase;
class ULevelStreamingDynamic;
enum class ETurnPhase : uint8;

/**
 * Starts the end-of-match show on every player's machine when the match ends.
 *
 * When the turn phase becomes Game Over, it loads the End Show Level (Project Settings > Game > Chaos Carnival >
 * Results) into the board world, far away from the board, points every local player's camera at the level's first
 * Camera Actor and takes the board HUD off the screen. The show itself is in the level: its actors start when it loads.
 *
 * Every machine loads its own copy, so nothing in the show is sent over the network. It reads the players'
 * Joker Cards, HP and Tickets, which every machine already has.
 *
 * The show's sounds play from here: a cannon shot when a human cannonball takes off, a bang and a cheer when it
 * lands, and the barker naming the winner once everyone has landed (Project Settings > Chaos Carnival Sounds).
 */
UCLASS()
class CHAOSCARNIVAL_API UEndShowSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * Starts the show on this machine. Does nothing if it already started or no End Show Level is set.
	 * Called on its own when the match ends; call it yourself to test the show.
	 */
	UFUNCTION(BlueprintCallable, Category = "End Show")
	void StartEndShow();

	/** True once the show has started on this machine. */
	UFUNCTION(BlueprintPure, Category = "End Show")
	bool HasEndShowStarted() const { return bStarted; }

protected:
	/** Only game worlds get the show, not the editor. */
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** Listens for the end of the match once the GameState exists. Clients get their GameState after loading. */
	void HandleGameStateSet(AGameStateBase* GameState);

	/** Starts the show when the turn phase becomes Game Over. */
	UFUNCTION()
	void HandleTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber);

	/** Switches the cameras and hides the HUD once the show level is in the world. */
	UFUNCTION()
	void HandleShowLevelShown();

	/**
	 * Plays the cannon sounds as the show's human cannonballs fly. Each one's flight is a Timeline: it plays from
	 * take-off to landing. Runs a few times a second while the show plays.
	 */
	void WatchCannonballs();

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> ShowLevel;

	FDelegateHandle GameStateSetHandle;

	bool bStarted = false;

	/** The show's human cannonball Blueprint. */
	UPROPERTY(Transient)
	TObjectPtr<UClass> CannonballClass;

	FTimerHandle CannonballTimer;

	/** Each cannonball seen, and whether it was flying when last checked. */
	TMap<TWeakObjectPtr<AActor>, bool> CannonballFlying;

	/** How many players are fired: one per player in the match. */
	int32 ExpectedLandings = 0;

	int32 Landings = 0;

	/** World time of the last landing, to name the winner even if a player was never fired. */
	double LastLandingTime = 0.0;
};
