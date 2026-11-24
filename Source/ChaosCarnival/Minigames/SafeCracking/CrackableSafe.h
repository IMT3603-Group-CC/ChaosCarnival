#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CrackableSafe.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UCameraComponent;
class UMaterialInterface;

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API ACrackableSafe : public AActor
{
	GENERATED_BODY()
public:
	/** Builds the station camera, hinged door and numbered dial as actor subobjects. */
	ACrackableSafe();
	/** Applies the station's paint color to its recolorable mesh parts. */
	virtual void OnConstruction(const FTransform& Transform) override;
	/** Animates the hinge toward its open angle and disables ticking once it arrives. */
	virtual void Tick(float Delta) override;
	/** Replicates the door's open state so each machine can animate its own hinge. */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Safe") int32 Station = 0;
	UPROPERTY(ReplicatedUsing=OnRep_Open) bool bOpen = false;
	/** The server opens the door once and requests an immediate replication update. */
	void Open();
	/** Sets the dial's local rotation from a reading of 100 divisions per revolution. */
	void SetDial(float Number);
	/** Returns the world-space point on the rotating grip used by the pawn's hand pose. */
	FVector GetGripLocation() const;
private:
	/** Starts the door animation and plays the unlock sound on machines with presentation. */
	UFUNCTION() void OnRep_Open();
	UPROPERTY() TObjectPtr<USceneComponent> Hinge;
	UPROPERTY() TObjectPtr<USceneComponent> Dial;
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Painted;
	UPROPERTY() TObjectPtr<UMaterialInterface> Paint;
	float DoorAngle = 0;
};
