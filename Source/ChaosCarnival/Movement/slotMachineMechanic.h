#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "slotMachineMechanic.generated.h"

class SWidget;

/** Symbols on the reels. The enum value is how many tiles the symbol is worth. */
UENUM(BlueprintType)
enum class ESlotSymbol : uint8
{
	None = 0 UMETA(Hidden),
	Apple = 1,
	Lemon = 2,
	Strawberry = 3,
	Grape = 4,
	Watermelon = 5,
	Clover = 6,
	Seven = 7
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSpinStarted);
/** Fires when the reels stop. Values[i] is the value of the symbol reel i landed on. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSpinFinished, const TArray<int32>&, Values);
/** Fires when the player has picked which of the rolled values to move. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMoveChosen, int32, MoveAmount);

/** Runtime state for one reel (not exposed to Blueprint). */
enum class ESlotReelState : uint8 { Stopped, Spinning, Settling };

struct FSlotReelRuntime
{
	FQuat BaseRotation = FQuat::Identity; // relative rotation the reel had before any spinning
	float Angle = 0.f;                    // current spin angle in degrees around SpinAxis
	float Speed = 0.f;                    // degrees per second while spinning
	float TargetAngle = 0.f;              // where the reel settles (unwrapped, lands on the rolled symbol)
	float StartAngle = 0.f;               // angle when settling began
	float SettleElapsed = 0.f;            // seconds spent settling
	float SettleDuration = 0.f;           // total seconds the settle takes
	ESlotReelState State = ESlotReelState::Stopped;
};

UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API USlotMachineMechanic : public UActorComponent
{
	GENERATED_BODY()

public:
	USlotMachineMechanic();

	/** Starts the reels; each reel rolls its own symbol. OnSpinFinished fires when the last reel stops,
	 *  then the player chooses a value with ChooseMove. Returns false if a spin or choice is still pending. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	bool Spin();

	/** Picks the value rolled on the given reel (0-based) as the move amount and fires OnMoveChosen.
	 *  Returns false if there is no choice pending or the index is invalid. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	bool ChooseMove(int32 ReelIndex);

	/** Manually choose which components are reels (in stop order). If never called, components tagged "Reel" are used. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	void SetReels(const TArray<USceneComponent*>& InReels);

	UFUNCTION(BlueprintPure, Category="Slot Machine")
	bool IsSpinning() const { return bIsSpinning; }

	/** True after the reels stopped and before the player picked a value. */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	bool IsAwaitingChoice() const { return bAwaitingChoice; }

	/** Symbols from the last spin, one per reel. */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	const TArray<ESlotSymbol>& GetRolledSymbols() const { return RolledSymbols; }

	/** Values from the last spin, one per reel. */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	TArray<int32> GetRolledValues() const;

	UFUNCTION(BlueprintPure, Category="Slot Machine")
	static int32 GetSymbolValue(ESlotSymbol Symbol) { return static_cast<int32>(Symbol); }

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinStarted OnSpinStarted;

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinFinished OnSpinFinished;

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnMoveChosen OnMoveChosen;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Show the built-in on-screen prompt for choosing a value. Turn off to drive ChooseMove from your own UI. */
	UPROPERTY(EditAnywhere, Category="Slot Machine")
	bool bShowChoicePrompt = true;

	/** Seconds to wait after the last reel stops before the choice prompt appears. */
	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="0"))
	float ChoicePromptDelay = 2.f;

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

	/** Extra full turns a reel makes while slowing down onto its symbol. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="0"))
	int32 ExtraTurnsWhenStopping = 0;

	/** Which symbol sits at each index around the reel (0..SymbolsPerReel-1), in spin order.
	 *  Indices that are missing or None are never rolled. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Symbols")
	TArray<ESlotSymbol> ReelSymbols;

	/** Per reel (in stop order): which symbol index faces the payline (middle row) at the reel's rest rotation.
	 *  Missing entries count as 0. Calibrate once in the editor. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Symbols")
	TArray<int32> ReelRestSymbol;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Reels;

	TArray<FSlotReelRuntime> ReelRuntime;

	bool bIsSpinning = false;
	bool bAwaitingChoice = false;
	float Elapsed = 0.f;
	TArray<int32> RolledSlots;          // per reel: symbol index that lands on the payline
	TArray<ESlotSymbol> RolledSymbols;  // per reel: symbol at that index

	TSharedPtr<SWidget> ChoicePrompt;
	FTimerHandle ChoicePromptTimer;
	bool bPrevShowMouseCursor = false;

	void ApplyReelRotation(int32 Index);
	void FinishSpin();
	void ShowChoicePrompt();
	void HideChoicePrompt();
};
