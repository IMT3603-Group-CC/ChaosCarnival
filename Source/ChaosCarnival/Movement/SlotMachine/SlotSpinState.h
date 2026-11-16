#pragma once

#include "CoreMinimal.h"
#include "SlotSymbolTypes.h"
#include "SlotSpinState.generated.h"

/**
 * @brief Everything a machine needs to show the server's last spin: what was rolled and how each reel moves.
 * The server writes it (USlotMachineMechanic::Spin) to AChaosCarnivalGameState, which replicates it to every client,
 * including players who join later. Clients only animate from it; they never roll or change it.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FSlotSpinState
{
	GENERATED_BODY()

	/** @brief Increases by one with every spin. 0 means the machine has not spun yet. */
	UPROPERTY(BlueprintReadOnly, Category="Slot Machine")
	int32 SpinId = 0;

	/** @brief The symbol each reel landed on, left to right. */
	UPROPERTY(BlueprintReadOnly, Category="Slot Machine")
	TArray<ESlotSymbol> RolledSymbols;

	/** @brief Per reel: the row of its strip that lands on the middle row. */
	UPROPERTY()
	TArray<int32> RolledRows;

	/** @brief Per reel: scroll speed in symbols per second (the server picks the random variation). */
	UPROPERTY()
	TArray<float> ReelSpeeds;

	/** @brief Per reel: how far the strip had scrolled when the spin started. */
	UPROPERTY()
	TArray<float> ReelStartPositions;

	/** @brief Server world time (AGameStateBase::GetServerWorldTimeSeconds) when the reels started. */
	UPROPERTY(BlueprintReadOnly, Category="Slot Machine")
	double StartServerTime = 0.0;

	/** @brief True after the reels stopped and before the active player picked a value. */
	UPROPERTY(BlueprintReadOnly, Category="Slot Machine")
	bool bAwaitingChoice = false;
};

/**
 * @brief How one reel moves during a spin, as a function of the time since the spin started.
 * Built from the replicated spin state, so every machine computes the same positions at the same time,
 * whatever its frame rate or when it joined.
 */
struct CHAOSCARNIVAL_API FSlotReelMotion
{
	/** @brief Where the strip was when the spin started (in symbols). */
	float StartPosition = 0.f;

	/** @brief Symbols per second while spinning. 0 for a reel that does not move. */
	float Speed = 0.f;

	/** @brief Seconds after the start when the reel begins to slow down. */
	float StopTime = 0.f;

	/** @brief Position (0..NumSymbols) when it begins to slow down. */
	float StopPosition = 0.f;

	/** @brief Where it comes to rest (not wrapped, so it is past StopPosition). */
	float TargetPosition = 0.f;

	/** @brief Seconds the slow-down takes. */
	float SettleDuration = 0.f;

	/**
	 * @brief Works out the motion of one reel.
	 * @param InStartPosition Where the strip is when the spin starts.
	 * @param InSpeed Symbols per second while spinning.
	 * @param InStopTime Seconds after the start when it begins to slow down.
	 * @param RolledRow The strip row that must end on the middle row. INDEX_NONE keeps the reel still.
	 * @param MiddleRowAtRest Which strip row shows in the middle before any scrolling.
	 * @param NumSymbols Symbols on the strip.
	 * @param ExtraLoops Extra full loops while slowing down.
	 */
	static FSlotReelMotion Make(float InStartPosition, float InSpeed, float InStopTime, int32 RolledRow,
		int32 MiddleRowAtRest, int32 NumSymbols, int32 ExtraLoops);

	/** @brief Seconds after the start when the reel is at rest. */
	float GetEndTime() const { return StopTime + SettleDuration; }

	/** @brief The strip position (0..NumSymbols) Time seconds after the start. Times past the end give the final position. */
	float Evaluate(float Time, int32 NumSymbols) const;
};
