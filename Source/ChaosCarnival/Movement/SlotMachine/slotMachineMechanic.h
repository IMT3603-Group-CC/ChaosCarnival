#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SlotSymbolTypes.h"
#include "slotMachineMechanic.generated.h"

class SWidget;
class UAudioComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/** 		Moved to SlotSymbolTypes.h
UENUM(BlueprintType)
enum class ESlotSymbol : uint8
{
	None = 0 UMETA(ToolTip="Blank or non-scoring icon; never lands on the middle row"),
	Apple = 1,
	Lemon = 2,
	Strawberry = 3,
	Grape = 4,
	Watermelon = 5,
	Clover = 6,
	Seven = 7
};*/ 

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSpinStarted);
/** Fires when the reels stop. Values[i] is the value of the symbol reel i landed on. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSpinFinished, const TArray<int32>&, Values);
/** Fires when the player has picked which of the rolled values to move. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMoveChosen, int32, MoveAmount);
/** Fires on every player's machine when the reels stop on a jackpot, e.g. for effects and sounds. Fires before OnSpinFinished. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnJackpot, ESlotJackpot, Jackpot);

/** The symbols on one reel strip, from the top of the texture column to the bottom. */
USTRUCT(BlueprintType)
struct FSlotReelStrip
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Slot Machine")
	TArray<ESlotSymbol> Symbols;
};

/** The result of the latest spin, sent from the server to every player's machine so their reels spin too. */
USTRUCT()
struct FSlotSpinState
{
	GENERATED_BODY()

	/** Per reel: strip row that lands on the middle row. */
	UPROPERTY()
	TArray<int32> Slots;

	/** Goes up by one every spin, so two spins with the same result still reach the players' machines. */
	UPROPERTY()
	uint8 SpinCount = 0;
};

/** Runtime state for one reel (not exposed to Blueprint). */
enum class ESlotReelState : uint8 { Stopped, Spinning, Settling };

struct FSlotReelRuntime
{
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Materials; // scrolling materials on the reel's meshes
	float Position = 0.f;                 // how many symbols the strip has scrolled down (0..SymbolsPerReel)
	float Speed = 0.f;                    // symbols per second while spinning
	float TargetPosition = 0.f;           // where the reel settles (unwrapped, lands on the rolled symbol)
	float StartPosition = 0.f;            // position when settling began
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

	/** Picks GetMoveOptions()[OptionIndex] as the move amount and fires OnMoveChosen. Without a three-of-a-kind
	 *  jackpot the option index is the reel index. Returns false if there is no choice pending or the index is invalid. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	bool ChooseMove(int32 OptionIndex);

	/** The move amounts the player can pick after the last spin: one per reel, or JackpotMinMove..JackpotMaxMove
	 *  after three of a kind. */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	TArray<int32> GetMoveOptions() const;

	/** The jackpot the last spin landed on (None if no jackpot). */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	ESlotJackpot GetJackpot() const { return Jackpot; }

	/** Joker Cards the spinning player gets for four of a kind (the TurnManager gives them). */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	int32 GetJackpotJokerCards() const { return JackpotJokerCards; }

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

	/** Turns the built-in on-screen choice prompt on or off, e.g. off when the player's own UI calls ChooseMove.
	 *  Checked when the reels stop. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	void SetShowChoicePrompt(bool bShow) { bShowChoicePrompt = bShow; }

	/** True if the built-in choice prompt opens after a spin. */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	bool GetShowChoicePrompt() const { return bShowChoicePrompt; }

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinStarted OnSpinStarted;

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnSpinFinished OnSpinFinished;

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnMoveChosen OnMoveChosen;

	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnJackpot OnJackpot;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Show the built-in on-screen prompt for choosing a value. Turn off to drive ChooseMove from your own UI. */
	UPROPERTY(EditAnywhere, Category="Slot Machine")
	bool bShowChoicePrompt = true;

	/** Seconds to wait after the last reel stops before the choice prompt appears. */
	UPROPERTY(EditAnywhere, Category="Slot Machine", meta=(ClampMin="0"))
	float ChoicePromptDelay = 2.f;

	/** Components with this tag are picked up as reels automatically (sorted left to right along the actor's X axis). */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels")
	FName ReelTag = TEXT("Reel");

	/** Material put on the reel meshes. Must have a scalar parameter (ScrollParameterName) that offsets the texture V.
	 *  If empty, the meshes keep their own material and that one needs the parameter. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels")
	TSoftObjectPtr<UMaterialInterface> ReelMaterial;

	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels")
	FName ScrollParameterName = TEXT("ScrollOffset");

	/** Symbols on each reel strip, i.e. icon rows in one texture column. One symbol is 1/SymbolsPerReel of the texture height. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="1"))
	int32 SymbolsPerReel = 12;

	/** Which strip row shows in the middle row of the screen before any scrolling. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="0"))
	int32 MiddleRowAtRest = 1;

	/** Scroll speed in symbols per second (each reel gets +-15% random variation). */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="1"))
	float SpinSpeed = 18.f;

	/** Seconds before the first reel starts stopping. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="0"))
	float SpinDuration = 1.5f;

	/** Extra seconds between each following reel stopping. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="0"))
	float StopDelay = 0.4f;

	/** Extra full loops of the strip a reel makes while slowing down onto its symbol. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Reels", meta=(ClampMin="0"))
	int32 ExtraLoopsWhenStopping = 0;

	/** Per reel (left to right): the symbols on its strip, top to bottom. Entries that are missing or None never land
	 *  on the middle row. Reels past the end of this list use the last strip. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Symbols")
	TArray<FSlotReelStrip> ReelStrips;

	/** Smallest move the player can pick after three of a kind. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Jackpot", meta=(ClampMin="1"))
	int32 JackpotMinMove = 1;

	/** Largest move the player can pick after three of a kind. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Jackpot", meta=(ClampMin="1"))
	int32 JackpotMaxMove = 10;

	/** Joker Cards the spinning player gets for four of a kind. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Jackpot", meta=(ClampMin="0"))
	int32 JackpotJokerCards = 2;

	/** Seconds the "JACKPOT!" banner stays on screen after three of a kind. 0 turns it off. */
	UPROPERTY(EditAnywhere, Category="Slot Machine|Jackpot", meta=(ClampMin="0"))
	float JackpotBannerDuration = 2.5f;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Reels;

	TArray<FSlotReelRuntime> ReelRuntime;

	/** Set by the server in Spin. The players' machines spin their reels to the same result when it arrives. */
	UPROPERTY(ReplicatedUsing=OnRep_SpinState)
	FSlotSpinState SpinState;

	UFUNCTION()
	void OnRep_SpinState();

	bool bIsSpinning = false;
	bool bAwaitingChoice = false;
	float Elapsed = 0.f;
	TArray<int32> RolledSlots;          // per reel: strip row that lands on the middle row
	TArray<ESlotSymbol> RolledSymbols;  // per reel: symbol at that index
	ESlotJackpot Jackpot = ESlotJackpot::None; // jackpot of RolledSymbols

	TSharedPtr<SWidget> ChoicePrompt;
	FTimerHandle ChoicePromptTimer;
	bool bPrevShowMouseCursor = false;

	TSharedPtr<SWidget> JackpotBanner;
	FTimerHandle JackpotBannerTimer;

	/** The reels whirring, stopped when they all stop. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SpinSound;

	/** Stops the reels whirring. */
	void StopSpinSound();

	const FSlotReelStrip* GetStrip(int32 ReelIndex) const;
	void StartReelAnimation();
	void ApplyReelScroll(int32 Index);
	void FinishSpin();
	void ShowChoicePrompt();
	void HideChoicePrompt();

	/** Shows "JACKPOT!" on this machine's screen for JackpotBannerDuration seconds. */
	void ShowJackpotBanner();
	void HideJackpotBanner();
};
