#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Camera/CameraShakeBase.h"
#include "BoardMonster.generated.h"

class ABoardMonsterManager;
class AChaosCarnivalPlayerState;
class UBoardPawnMovementComponent;
class USkeletalMeshComponent;
class UAnimSequence;
class USoundBase;
class UPointLightComponent;

/** @brief Short camera shake played for the player Knellmare launches. */
UCLASS()
class UMonsterImpactShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UMonsterImpactShake(const FObjectInitializer& Init);
};

/** @brief Replicated action or pose. Each monster uses only the states relevant to its behavior. */
UENUM(BlueprintType)
enum class EMonsterState : uint8
{
	Inactive, Spawning, Searching, Pursuing, Attacking, Defeated, Despawning,
	Accelerating, Charging, Headbutting, LaunchingPlayer, SelectingTile, Moving, Blocking, LiningUp
};

/**
 * @brief Base actor for a board monster. The server controls actions and each machine presents the replicated state.
 *
 * The manager calls Act when this monster is next in the queue. Wait and MoveTo resume the action through Think.
 * Each action must eventually call Manager->FinishAction() or retire the monster so the turn can continue.
 * Tick only animates the mesh and light.
 */
UCLASS(Abstract, Blueprintable)
class CHAOSCARNIVAL_API ABoardMonster : public AActor
{
	GENERATED_BODY()
public:
	ABoardMonster();

	/** @brief Binds the server-side manager, spawn tile and initial target before the first action. */
	virtual void Initialize(ABoardMonsterManager& Board, AActor* SpawnTile, int32 Player);
	/** @brief Starts one action from the manager's queue. */
	virtual void Act() {}
	/** @brief Called with the completed round number before the turn manager increments it. */
	virtual void RoundEnded(int32 Round) {}
	/** @brief Cancels the current action. By default, return to the last confirmed tile and wait for another landing. */
	virtual void Interrupt();
	/** @return The player-facing description of this monster's current condition. */
	virtual FText Status() const;

	/** @brief Shows the spawn to local players until a shared deadline in server world seconds. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastShowSpawnCamera(double ServerEndTime);
	/** @brief Leaves play immediately and schedules actor destruction after the exit pose. */
	void Withdraw();

	/** @brief Last confirmed board position. Stays at the origin during travel to the next tile. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category="Monster")
	TObjectPtr<AActor> CurrentTile;
	/** @brief Board player index of the target, or INDEX_NONE when the monster has no target. */
	UPROPERTY(ReplicatedUsing=UpdateStatus, BlueprintReadOnly, Category="Monster")
	int32 TargetIndex = INDEX_NONE;
	UPROPERTY(ReplicatedUsing=OnRep_State, BlueprintReadOnly, Category="Monster")
	EMonsterState State = EMonsterState::Inactive;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Presentation")
	FText MonsterName;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USkeletalMeshComponent> Body;
	/** @brief Default looping clip used when a state has no dedicated animation. */
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> Locomotion;
	/** @brief Loops during pursuit, acceleration and charging. */
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> TravelAnimation;
	/** @brief Loops while lining up a charge or holding a block. */
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> StanceAnimation;
	/** @brief One-shot clip for a bite, headbutt or launch. */
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> AttackAnimation;
	/** @brief Optional reaction that briefly interrupts the current pose when a player hits the monster. */
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> HurtAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> DeathAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<USoundBase> Footstep;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<USoundBase> Impact;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** @brief Applies the new pose and status on the host and requests a replication update for clients. */
	void SetState(EMonsterState Next);
	/** @brief Resolves the target's display name from the turn manager or replicated player states. */
	FText GetTargetLabel() const;
	UFUNCTION()
	void UpdateStatus();

	/**
	 * @brief Travels one link, then rechecks the destination before committing CurrentTile and calling Think.
	 * @param Next Adjacent destination, or the exit tile when leaving a portal entrance.
	 * @param Seconds Duration of an ordinary step. Portals use their own travel time.
	 * @param InitialSpeedRatio Starting speed divided by average speed. One gives constant speed.
	 */
	void MoveTo(AActor* Next, float Seconds, float InitialSpeedRatio = 1.f);
	/** @brief Continues the server action when a wait ends or a step finishes, including a rejected step. */
	virtual void Think() {}
	/** @brief Schedules Think, allowing at least the cutaway duration for the first spawn pose. */
	void Wait(float Seconds);
	/** @brief Loads the mesh and default clip by name. Optional clip suffixes are relative to the mesh path. */
	void ConfigureArt(const TCHAR* Folder, const TCHAR* Name, const TCHAR* Travel, const TCHAR* Attack, const TCHAR* Stance);
	/** @brief Plays a cosmetic footstep or impact, with an optional hurt reaction for the monster. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastCue(bool Hit, bool Hurt, float Pitch);
	UPROPERTY(Transient)
	TObjectPtr<ABoardMonsterManager> Manager;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoardPawnMovementComponent> Movement;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Aura;
	FTimerHandle Timer;
private:
	friend class FBoardMonsterAnimationTest;
	UFUNCTION()
	void OnRep_State();
	void PlayStateAnimation();
	void Arrive();
	TWeakObjectPtr<AActor> Destination;
	float PoseTime = 0;
	float HurtTime = 0;
	FVector BaseScale = FVector::ZeroVector;
	float MeshYaw = 0.f;
};

/** @brief Pursues the triggering player across landings until defeated by strikes or a rescue tile. */
UCLASS()
class CHAOSCARNIVAL_API AGallowgrin : public ABoardMonster
{
	GENERATED_BODY()
public:
	AGallowgrin();
	virtual void Initialize(ABoardMonsterManager& Board, AActor* Tile, int32 Player) override;
	virtual void Act() override;
	virtual FText Status() const override;

	/** @return True for a successful strike from the same or a neighboring tile, once per player per round per hunter. */
	bool HitBy(int32 Player, int32 Round);
	/** @return True when a searching hunter has a clear route to its target and its bite is ready. */
	bool CanFinishHunt() const;
	/** @brief Ends the hunt immediately while the defeat animation finishes. */
	void Defeat();
	/** @brief Picks the nearest reachable standing player by tile count, or clears the target if none qualify. */
	void Retarget();
	UPROPERTY(ReplicatedUsing=UpdateStatus, BlueprintReadOnly, Category="Monster")
	int32 Health = 0;
protected:
	virtual void Think() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
	int32 StepsLeft = 0;
	int32 AttackWait = 0;
	TMap<int32,int32> LastStrikeRound;
};

/**
 * @brief Warns the triggering player on spawn, then charges on a subsequent action before the turn changes.
 * A successful headbutt launches the player to a forward tile. Knellmare leaves after the attempt.
 */
UCLASS()
class CHAOSCARNIVAL_API AKnellmare : public ABoardMonster
{
	GENERATED_BODY()
public:
	AKnellmare();
	virtual void Act() override;
	virtual void Interrupt() override;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TSubclassOf<UCameraShakeBase> ImpactShake;
protected:
	virtual void Think() override;
private:
	TSet<TWeakObjectPtr<AActor>> Visited;
	float Speed = 0;
	float RunUp = 0;
	FTimerHandle ChargeCue;
	void BeginCharge();
};

/** @brief Closes one safe board tile for a set number of full rounds. Blocking monsters skip the landing queue. */
UCLASS()
class CHAOSCARNIVAL_API AThornmantle : public ABoardMonster
{
	GENERATED_BODY()
public:
	AThornmantle();
	virtual void Initialize(ABoardMonsterManager& Board, AActor* Tile, int32 Player) override;
	virtual void Act() override;
	virtual void Interrupt() override;
	virtual void RoundEnded(int32 Round) override;
	virtual FText Status() const override;
	/** @brief Full rounds remaining, excluding the round in which the block appeared. */
	UPROPERTY(ReplicatedUsing=UpdateStatus, BlueprintReadOnly, Category="Monster")
	int32 RoundsLeft = 0;
protected:
	virtual void Think() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
	void PlaceOnCurrentTile();
	int32 LastCountedRound = 0;
};
