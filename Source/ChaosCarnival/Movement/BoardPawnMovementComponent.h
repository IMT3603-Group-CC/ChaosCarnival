#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BoardPawnMovementComponent.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UAnimSequence;
class USkeletalMeshComponent;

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
	UPROPERTY()
	bool bPortal = false;
	UPROPERTY()
	FVector EntranceGate = FVector::ZeroVector;
	UPROPERTY()
	FVector ExitGate = FVector::ZeroVector;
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
	void StartTravel(const FVector& Destination, float Duration);
	void StopTravel(bool bComplete);
	static constexpr float PortalDuration = 1.8f;
	void StartPortalTravel(FVector EntranceGate, FVector ExitGate, const FVector& Destination);
	bool IsPortalTravel() const { return Travel.bPortal; }

	UFUNCTION(BlueprintPure, Category = "Board|Animation")
	bool IsMoving() const { return Travel.Duration > 0.0f; }

	/**
	 * Replaces the idle and moving animations, e.g. after the pawn's model changed, and plays the right one now.
	 * Both must use the skeleton of the pawn's mesh.
	 */
	void SetAnimations(UAnimSequence* Idle, UAnimSequence* Moving);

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
};
