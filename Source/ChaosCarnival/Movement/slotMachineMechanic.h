#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "slotMachineMechanic.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSpinStarted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSpinFinished, int32, MoveAmount);

/** Runtime state for one reel (not exposed to Blueprint). */
enum class ESlotReelState : uint8 { Stopped, Spinning, Settling };

struct FSlotReelRuntime
{
	FQuat BaseRotation = FQuat::Identity; // relative rotation the reel had before any spinning
	float Angle = 0.f;                    // current spin angle in degrees around SpinAxis
	float Speed = 0.f;                    // degrees per second while spinning
	float TargetAngle = 0.f;              // where the reel settles (a symbol boundary)
	ESlotReelState State = ESlotReelState::Stopped;
};

UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API USlotMachineMechanic : public UActorComponent
{
	GENERATED_BODY()

public:
	USlotMachineMechanic();

	/** Starts the reels. Returns the rolled result right away; OnSpinFinished fires when the last reel stops.
	 *  Returns 0 (and does nothing) if a spin is already running. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	int32 Spin();

	/** Manually choose which components are reels (in stop order). If never called, components tagged "Reel" are used. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	void SetReels(const TArray<USceneComponent*>& InReels);

	UFUNCTION(BlueprintPure, Category="Slot Machine")
	bool IsSpinning() const { return bIsSpinning; }

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinStarted OnSpinStarted;

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinFinished OnSpinFinished;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="1"))
	int32 MinMove = 1;

	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="1"))
	int32 MaxMove = 6;

	/** Components with this tag are picked up as reels automatically (sorted by name). */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels")
	FName ReelTag = TEXT("Reel");

	/** Local axis each reel rotates around. Try (0,1,0) or (0,0,1) if the reels spin the wrong way. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels")
	FVector SpinAxis = FVector(1.f, 0.f, 0.f);

	/** How many symbols are around each reel; reels always stop with a symbol lined up. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="1"))
	int32 SymbolsPerReel = 8;

	/** Spin speed in degrees per second (each reel gets +-15% random variation). Negative spins the other way. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels")
	float SpinSpeed = 900.f;

	/** Seconds before the first reel starts stopping. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="0"))
	float SpinDuration = 1.5f;

	/** Extra seconds between each following reel stopping. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="0"))
	float StopDelay = 0.4f;

	/** Speed (degrees per second) a reel uses to click into its final symbol. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="1"))
	float SettleSpeed = 200.f;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Reels;

	TArray<FSlotReelRuntime> ReelRuntime;

	bool bIsSpinning = false;
	float Elapsed = 0.f;
	int32 PendingResult = 0;

	void ApplyReelRotation(int32 Index);
	void FinishSpin();
};
