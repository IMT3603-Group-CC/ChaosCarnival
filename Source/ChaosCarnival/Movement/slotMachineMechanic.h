#pragma once


#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "slotMachineMechanic.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSpinFinished, int32, MoveAmount);

UCLASS()
class CHAOSCARNIVAL_API ASlotMachineMechanic : public AActor
{
	GENERATED_BODY()

public:
	ASlotMachineMechanic();

	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	int32 Spin();

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinFinished OnSpinFinished;

protected:
	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="1"))
	int32 MinMove = 1;

	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="1"))
	int32 MaxMove = 6;
};6