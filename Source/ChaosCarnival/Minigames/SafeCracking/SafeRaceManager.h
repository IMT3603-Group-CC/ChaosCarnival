#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameBase.h"
#include "SafeRaceTypes.h"
#include "SafeRaceManager.generated.h"

class ASafeCrackingPawn;
class ACrackableSafe;

// Never reflected or replicated: even the owning client receives only proximity feedback.
struct FSafeSecret
{
	int32 Targets[3] = {};
	float Dial = 0;
	int8 Rotation = 0;
	int8 LastDirection = 0;
	float Travel = 0;
	double IntegratedAt = 0;
	double LastInput = 0;
	double LastConfirm = -1;
	uint32 RotationSequence = 0;
	uint32 ConfirmationSequence = 0;
	TWeakObjectPtr<ASafeCrackingPawn> Pawn;
};

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API ASafeRaceManager : public AMinigameBase
{
	GENERATED_BODY()
public:
	ASafeRaceManager();
	virtual FTransform GetSpawnTransform(int32 PlayerIndex) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated, BlueprintReadOnly) ESafeRacePhase Phase = ESafeRacePhase::WaitingForPlayers;
	UPROPERTY(Replicated, BlueprintReadOnly) TArray<FSafeStanding> Standings;
	UPROPERTY(Replicated, BlueprintReadOnly) double StartTime = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) double FinishedTime = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 WinnerSlot = INDEX_NONE;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 Session = 0;
	UPROPERTY(Replicated) TArray<TObjectPtr<ACrackableSafe>> Safes;
	double Now() const;
	void Input(ASafeCrackingPawn* Pawn, int32 InSession, uint32 Sequence, int8 Rotation, bool Confirm);
	bool IsLocked() const { return Phase >= ESafeRacePhase::Countdown && Phase < ESafeRacePhase::CleaningUp; }
protected:
	virtual void OnMinigameStarted_Implementation() override;
private:
	friend class FSafeRaceAuthorityTest;
	friend class FSafePIEScenario;
	void Pulse();
	void Integrate(int32 Slot, double Time);
	void Rank();
	void Finalize(int32 Slot);
	void Cleanup();
	void Forfeit(int32 Slot);
	int32 FindSlot(const ASafeCrackingPawn* Pawn) const;
	FSafeSecret Secrets[4];
	FTimerHandle PulseTimer;
	FTimerHandle CleanupTimer;
	bool bStandalone = false;
};
