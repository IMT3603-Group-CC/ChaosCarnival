#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "SafeRaceTypes.h"
#include "SafeSecret.h"
#include "SafeRaceManager.generated.h"

class ASafeCrackingPawn;
class ACrackableSafe;

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API ASafeRaceManager : public AMinigameBase
{
	GENERATED_BODY()
public:
	/** Configures the replicated four-station race, its pawn and fallback spawns. The race manages its own deadlines. */
	ASafeRaceManager();
	/** Places the player facing their assigned safe, using the base spawn transform when the station is unavailable. */
	virtual FTransform GetSpawnTransform(int32 PlayerIndex) const override;
	/** On the server, discovers safes in this level, orders them by station and starts the race timer. */
	virtual void BeginPlay() override;
	/** Cancels both timers and releases surviving pawns when the manager leaves play. */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Publishes session timing, results, standings and station references to clients. */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated, BlueprintReadOnly) ESafeRacePhase Phase = ESafeRacePhase::WaitingForPlayers;
	UPROPERTY(Replicated, BlueprintReadOnly) TArray<FSafeStanding> Standings;
	UPROPERTY(Replicated, BlueprintReadOnly) double StartTime = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) double FinishedTime = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 WinnerSlot = INDEX_NONE;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 Session = 0;
	UPROPERTY(Replicated) TArray<TObjectPtr<ACrackableSafe>> Safes;
	/** Returns synchronized server time in seconds, falling back to world time before the game state exists. */
	double Now() const;
	/** Validates the session and sequence on the server, advances the dial and resolves optional lock attempts. */
	void Input(ASafeCrackingPawn* Pawn, int32 InSession, uint32 Sequence, int8 Rotation, bool Confirm);
	/** Keeps the session locked from countdown through the results display until cleanup begins. */
	bool IsLocked() const { return Phase >= ESafeRacePhase::Countdown && Phase < ESafeRacePhase::CleaningUp; }
protected:
	/** Validates four distinct participants and four safes, then seeds equal-length combinations and a shared start time. */
	virtual void OnMinigameStarted_Implementation() override;
private:
	/** Applies the confirmation cooldown and updates the stage, penalty or winner for an accepted input. */
	void ResolveConfirmation(int32 Slot, double Time);
	/** Starts the standalone race when four pawns have player states. */
	void TryStartStandaloneRace();
	/** Starts ready competitors and seeds their dial clocks at the end of the countdown. */
	void ActivateRace(double Time);
	/** Checks station availability and deadlines, sends dial feedback and ends an exhausted race. */
	void UpdateCompetitors(double Time);
	friend class FSafeRaceAuthorityTest;
	friend class FSafePIEScenario;
	/** Drives standalone startup, countdown, dial feedback, forfeits and deadline expiry on the server timer. */
	void Pulse();
	/** Writes one-based ranks into the existing slot-indexed standings. */
	void Rank();
	/**
	 * On the server, locks the standings once and converts ranks to scores for FinishMinigame.
	 * Cleanup calls FinishMinigame after the seven-second results hold.
	 * @param Slot Winning station index, or INDEX_NONE to finish without awarding placement rewards.
	 */
	void Finalize(int32 Slot);
	/** Releases station controls and hands the final results back to the minigame framework. */
	void Cleanup();
	/** Marks the slot disconnected and stops its dial when the participant or station becomes unavailable. */
	void Forfeit(int32 Slot);
	/** Returns the participant's standings index, or INDEX_NONE when the pawn has no entry. */
	int32 FindSlot(const ASafeCrackingPawn* Pawn) const;
	FSafeSecret Secrets[4];
	FTimerHandle PulseTimer;
	FTimerHandle CleanupTimer;
	bool bStandalone = false;
};
