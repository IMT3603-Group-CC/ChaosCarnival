#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "slotMachineMechanic.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSpinFinished, int32, MoveAmount);

UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API USlotMachineMechanic : public UActorComponent
{
	GENERATED_BODY()

public:
	USlotMachineMechanic();

	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	int32 Spin();

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinFinished OnSpinFinished;

protected:
	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="1"))
	int32 MinMove = 1;

	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="1"))
	int32 MaxMove = 6;
};