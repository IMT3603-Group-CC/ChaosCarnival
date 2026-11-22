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
	ACrackableSafe();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float Delta) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Safe") int32 Station = 0;
	UPROPERTY(ReplicatedUsing=OnRep_Open) bool bOpen = false;
	void Open();
	void SetDial(float Number);
	FVector GetGripLocation() const;
private:
	UFUNCTION() void OnRep_Open();
	UPROPERTY() TObjectPtr<USceneComponent> Hinge;
	UPROPERTY() TObjectPtr<USceneComponent> Dial;
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Painted;
	UPROPERTY() TObjectPtr<UMaterialInterface> Paint;
	float DoorAngle = 0;
};
