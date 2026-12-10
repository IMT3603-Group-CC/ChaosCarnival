#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BoardPawnMovementComponent.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UAnimSequence;
class USkeletalMeshComponent;
class USoundBase;

USTRUCT()
struct FBoardPawnTravel
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Start = FVector::ZeroVector;
	UPROPERTY()
	FVector Destination = FVector::ZeroVector;
	UPROPERTY()
	FRotator Facing = FRotator::ZeroRotator;
	UPROPERTY()
	double StartTime = 0.0;
	UPROPERTY()
	float Duration = 0.0f;
	/** Initial speed divided by average speed. One gives uniform board movement. */
	UPROPERTY()
	float InitialSpeedRatio = 1.f;
	UPROPERTY()
	bool bPortal = false;
	UPROPERTY()
	FVector EntranceGate = FVector::ZeroVector;
	UPROPERTY()
	FVector ExitGate = FVector::ZeroVector;
	/** Knocked back: keeps facing the same way and hops there instead of walking. */
	UPROPERTY()
	bool bKnockBack = false;
};

/** Server-authored tile travel, sampled locally so every player sees continuous movement. */
UCLASS(ClassGroup = (Movement), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UBoardPawnMovementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoardPawnMovementComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void StartTravel(const FVector& Destination, float Duration, float InitialSpeedRatio = 1.f);
	void StopTravel(bool bComplete);
	static constexpr float PortalDuration = 1.8f;
	void StartPortalTravel(FVector EntranceGate, FVector ExitGate, const FVector& Destination);
	bool IsPortalTravel() const { return Travel.bPortal; }
	/** True while the pawn hops back to where it was knocked back to. */
	bool IsKnockedBack() const { return Travel.bKnockBack && IsMoving(); }

	/**
	 * Knocks the pawn back to Destination: it hops there without turning round, and lands after Duration (server only).
	 * A Duration of 0 puts it there at once.
	 */
	void KnockBack(const FVector& Destination, float Duration);

	UFUNCTION(BlueprintPure, Category = "Board|Animation")
	bool IsMoving() const { return Travel.Duration > 0.0f; }

	/**
	 * Replaces the idle and moving animations, e.g. after the pawn's model changed, and plays the right one now.
	 * Both must use the skeleton of the pawn's mesh.
	 */
	void SetAnimations(UAnimSequence* Idle, UAnimSequence* Moving);

	/**
	 * Plays Animation once in place of the idle, e.g. when the player uses an item. Moving cuts it short.
	 * Call with null to go back to the idle. Must use the skeleton of the pawn's mesh.
	 */
	void PlayOneShot(UAnimSequence* Animation);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastAnvilImpact(bool bBlocked, bool bKnockedOut);
	float GetAnvilReactionDuration() const;

	/** How high a knocked-back pawn hops. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Board|Movement", meta = (ClampMin = "0", Units = "cm"))
	float KnockBackHopHeight = 120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Board|Animation")
	TObjectPtr<UAnimSequence> IdleAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Board|Animation")
	TObjectPtr<UAnimSequence> MovingAnimation;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION()
	void OnRep_Travel();
	void UpdateAnimation(bool bMoving);
	double GetServerTime() const;
	void BeginPortalVisuals();
	void ClearPortalVisuals();
	void SamplePortal(float Alpha);
	UStaticMeshComponent* CreateGateSurface(FVector Gate, FVector TowardTile, bool bExit);

	UPROPERTY()
	TObjectPtr<UStaticMesh> PortalPlane;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> PortalMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> GateSurfaces;

	FVector PortalMeshScale = FVector::OneVector;
	bool bPortalVisualsActive = false;
	bool bSampledExit = false;

	UPROPERTY(ReplicatedUsing = OnRep_Travel)
	FBoardPawnTravel Travel;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> PlayingAnimation;
	/** See PlayOneShot. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> OneShotAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AnvilFall;
	UPROPERTY()
	TObjectPtr<UAnimSequence> AnvilStand;
	UPROPERTY()
	TObjectPtr<USoundBase> AnvilHitSound;
	bool bStayDown = false;
};
