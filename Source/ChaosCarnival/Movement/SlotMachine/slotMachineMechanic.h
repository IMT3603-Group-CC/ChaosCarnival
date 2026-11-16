#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SlotSymbolTypes.h"
#include "SlotSpinState.h"
#include "slotMachineMechanic.generated.h"

class SWidget;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class AChaosCarnivalGameState;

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
/** Fires on every machine (server and clients) when its reels have visually stopped. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVisualSpinFinished, int32, SpinId);

/** The symbols on one reel strip, from the top of the texture column to the bottom. */
USTRUCT(BlueprintType)
struct FSlotReelStrip
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Slot Machine")
	TArray<ESlotSymbol> Symbols;
};

/** Runtime state for one reel (not exposed to Blueprint). */
struct FSlotReelRuntime
{
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Materials; // scrolling materials on the reel's meshes
	float Position = 0.f;                 // how many symbols the strip has scrolled down (0..SymbolsPerReel)
	FSlotReelMotion Motion;               // how the reel moves during the current spin
};

/**
 * Slot machine with scrolling reels.
 *
 * Game logic runs on the server only: Spin rolls the symbols, the machine then waits for ChooseMove, and
 * OnSpinStarted / OnSpinFinished / OnMoveChosen fire there. The spin is written to AChaosCarnivalGameState
 * (FSlotSpinState), which replicates it, and every machine plays the same reel animation from it, so all players
 * see the reels stop on the server's symbols. Clients only animate: their Spin and ChooseMove do nothing.
 * The owning level actor does not need to replicate.
 */
UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API USlotMachineMechanic : public UActorComponent
{
	GENERATED_BODY()

public:
	USlotMachineMechanic();

	/** Server only. Starts the reels; each reel rolls its own symbol. OnSpinFinished fires when the last reel stops,
	 *  then the player chooses a value with ChooseMove. Returns false if a spin or choice is still pending,
	 *  or when called on a client. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	bool Spin();

	/** Server only. Picks the value rolled on the given reel (0-based) as the move amount and fires OnMoveChosen.
	 *  Returns false if there is no choice pending, the index is invalid, or when called on a client. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	bool ChooseMove(int32 ReelIndex);

	/** The last spin as every machine sees it (SpinId 0 before the first spin). */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	const FSlotSpinState& GetSpinState() const { return SpinState; }

	/** Manually choose which components are reels (in stop order). If never called, components tagged "Reel" are used. */
	UFUNCTION(BlueprintCallable, Category="Slot Machine")
	void SetReels(const TArray<USceneComponent*>& InReels);

	/** True while the reels turn (on clients: while they are shown turning). */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	bool IsSpinning() const { return bIsSpinning; }

	/** True after the reels stopped and before the player picked a value. On clients this mirrors the server. */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	bool IsAwaitingChoice() const { return bAwaitingChoice; }

	/** Symbols from the last spin, one per reel (the server's roll, also on clients). */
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

	/** Fires on every machine when its reels have visually stopped, e.g. for sounds or UI. No game logic here. */
	UPROPERTY(BlueprintAssignable, Category="Slot Machine")
	FOnVisualSpinFinished OnVisualSpinFinished;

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

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Reels;

	TArray<FSlotReelRuntime> ReelRuntime;

	bool bIsSpinning = false;
	bool bAwaitingChoice = false;
	TArray<int32> RolledSlots;          // per reel: strip row that lands on the middle row
	TArray<ESlotSymbol> RolledSymbols;  // per reel: symbol at that index

	/** The last spin. Written by the server's Spin; on clients the copy received from the game state. */
	FSlotSpinState SpinState;

	/** Seconds since the shown spin started. Starts later than 0 on a client that receives the spin late. */
	float VisualElapsed = 0.f;

	/** Seconds after the start when the last reel is at rest. */
	float VisualDuration = 0.f;

	/** True while the reels are animated from SpinState. */
	bool bVisualSpinActive = false;

	/** The game state the spin state comes from (and, on the server, goes to). */
	TWeakObjectPtr<AChaosCarnivalGameState> BoundGameState;
	FDelegateHandle SpinStateChangedHandle;

	TSharedPtr<SWidget> ChoicePrompt;
	FTimerHandle ChoicePromptTimer;
	bool bPrevShowMouseCursor = false;

	const FSlotReelStrip* GetStrip(int32 ReelIndex) const;
	void ApplyReelScroll(int32 Index);

	/** Server: the reels stopped. Waits for a choice and fires OnSpinFinished (game logic). */
	void FinishSpin();
	void ShowChoicePrompt();
	void HideChoicePrompt();

	/**
	 * True where the game logic runs: the server or a standalone game. The owning level actor is not replicated,
	 * so HasAuthority() is also true on clients and cannot be used for this.
	 */
	bool HasGameAuthority() const;

	/** Server world time, the same clock on every machine (world time if there is no game state). */
	double GetServerTimeSeconds() const;

	/** Server: copies SpinState to the game state, which replicates it. */
	void PublishSpinState();

	/** Client: shows the spin state the server sent. A new SpinId starts the reels, caught up to the server's time. */
	void ApplyReplicatedSpinState(const FSlotSpinState& NewState);

	/** Any machine: sets up each reel's motion for this spin and starts animating from InitialElapsed seconds in. */
	void StartVisualSpin(const FSlotSpinState& State, float InitialElapsed);

	/** Moves every reel to where its motion is at VisualElapsed. */
	void UpdateReelPositions();

	/** Any machine: the reels reached their final symbols. Runs FinishSpin on the server. */
	void FinishVisualSpin();

	/** Automation tests only: make this copy behave like a client's in a standalone test world. */
	bool bActAsClientForTests = false;
	friend class FSlotSpinSyncTest;
};
