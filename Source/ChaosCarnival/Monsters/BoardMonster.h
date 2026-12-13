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
UCLASS()
class UMonsterImpactShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UMonsterImpactShake(const FObjectInitializer& Init);
};

UENUM(BlueprintType)
enum class EMonsterState : uint8
{
	Inactive, Spawning, Searching, Pursuing, Attacking, Defeated, Despawning,
	Accelerating, Charging, Headbutting, LaunchingPlayer, SelectingTile, Moving, Blocking, LiningUp
};

UCLASS(Abstract, Blueprintable)
class CHAOSCARNIVAL_API ABoardMonster : public AActor
{
	GENERATED_BODY()
public:
	ABoardMonster();
	virtual void Initialize(ABoardMonsterManager& Board, AActor* SpawnTile, int32 Player);
	virtual void Act() {}
	virtual void RoundEnded(int32 Round) {}
	virtual void Interrupt();
	virtual FText Status() const;
	UFUNCTION(NetMulticast, Reliable)
	void MulticastShowSpawnCamera(double ServerEndTime);
	void Withdraw();
	UPROPERTY(Replicated, BlueprintReadOnly, Category="Monster")
	TObjectPtr<AActor> CurrentTile;
	UPROPERTY(ReplicatedUsing=UpdateStatus, BlueprintReadOnly, Category="Monster")
	int32 TargetIndex = INDEX_NONE;
	UPROPERTY(ReplicatedUsing=OnRep_State, BlueprintReadOnly, Category="Monster")
	EMonsterState State = EMonsterState::Inactive;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Presentation")
	FText MonsterName;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> Locomotion;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> TravelAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> StanceAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Presentation")
	TObjectPtr<UAnimSequence> AttackAnimation;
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
	void SetState(EMonsterState Next);
	FText GetTargetLabel() const;
	UFUNCTION()
	void UpdateStatus();
	void MoveTo(AActor* Next, float Seconds, float InitialSpeedRatio = 1.f);
	virtual void Think() {}
	void Wait(float Seconds);
	void ConfigureArt(const TCHAR* Folder, const TCHAR* Name, const TCHAR* Travel, const TCHAR* Attack, const TCHAR* Stance);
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

UCLASS()
class CHAOSCARNIVAL_API AGallowgrin : public ABoardMonster
{
	GENERATED_BODY()
public:
	AGallowgrin();
	virtual void Initialize(ABoardMonsterManager& Board, AActor* Tile, int32 Player) override;
	virtual void Act() override;
	virtual FText Status() const override;
	bool HitBy(int32 Player, int32 Round);
	bool CanFinishHunt() const;
	void Defeat();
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
	UPROPERTY(ReplicatedUsing=UpdateStatus, BlueprintReadOnly, Category="Monster")
	int32 RoundsLeft = 0;
protected:
	virtual void Think() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
	void PlaceOnCurrentTile();
	int32 LastCountedRound = 0;
};
