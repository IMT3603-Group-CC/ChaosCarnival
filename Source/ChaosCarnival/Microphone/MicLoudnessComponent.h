#pragma once

#include "CoreMinimal.h"
#include "AudioCaptureCore.h"
#include "Components/ActorComponent.h"
#include "HAL/CriticalSection.h"
#include "MicLoudnessComponent.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogMicLoudness, Log, All);

/**
 * Listens to the default microphone on this machine and measures how loud it is.
 *
 * Only captures on the machine that owns it: add it to a PlayerController or Pawn, and it does nothing
 * unless that player is controlled here. Nothing is sent over the network; a minigame that needs the
 * loudness on the server sends GetLoudness() up itself, for example a few times per second.
 *
 * Loudness is measured as the RMS level in dBFS, smoothed, and mapped to 0-1 between SilenceDb and LoudDb.
 *
 * Debugging (console):
 *  - cc.Mic.Test               Toggles a mic meter on the local player.
 *  - cc.Mic.ShowDebug 1        Shows a meter for every mic component.
 *  - cc.Mic.FakeLoudness 0.8   Pretends every mic is this loud (0-1). -1 turns it off. Useful in PIE,
 *                              where every client shares the same physical mic.
 */
UCLASS(ClassGroup = (Audio), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UMicLoudnessComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMicLoudnessComponent();
	virtual ~UMicLoudnessComponent() override;

	/**
	 * Opens the default microphone and starts measuring.
	 *
	 * @return true if capturing; false if the owner isn't controlled on this machine or no mic could be opened
	 */
	UFUNCTION(BlueprintCallable, Category = "Microphone")
	bool StartCapture();

	/** Stops measuring and closes the microphone. Loudness drops to 0. */
	UFUNCTION(BlueprintCallable, Category = "Microphone")
	void StopCapture();

	/** True while the microphone is open and being measured. */
	UFUNCTION(BlueprintPure, Category = "Microphone")
	bool IsCapturing() const;

	/** Gets the current smoothed loudness, from 0 (SilenceDb or quieter) to 1 (LoudDb or louder). */
	UFUNCTION(BlueprintPure, Category = "Microphone")
	float GetLoudness() const;

	/** Gets the current smoothed level in dBFS (0 is the loudest the mic can record, quieter is negative). */
	UFUNCTION(BlueprintPure, Category = "Microphone")
	float GetLoudnessDb() const { return SmoothedDb; }

	/** Gets the highest loudness (0-1) since capturing started or ResetPeak was called. */
	UFUNCTION(BlueprintPure, Category = "Microphone")
	float GetPeakLoudness() const { return PeakLoudness; }

	/** Starts tracking the peak loudness again from now. */
	UFUNCTION(BlueprintCallable, Category = "Microphone")
	void ResetPeak() { PeakLoudness = 0.f; }

	/** Gets the name of the microphone being used, or empty when not capturing. */
	UFUNCTION(BlueprintPure, Category = "Microphone")
	FString GetDeviceName() const { return DeviceName; }

	/** Starts capturing automatically when the game starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Microphone")
	bool bStartOnBeginPlay = false;

	/** Levels at or below this (dBFS) count as silence, loudness 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Microphone", meta = (Units = "dB"))
	float SilenceDb = -50.f;

	/** Levels at or above this (dBFS) count as the loudest, loudness 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Microphone", meta = (Units = "dB"))
	float LoudDb = -6.f;

	/** How fast the loudness rises when the sound gets louder. Lower is snappier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Microphone", meta = (ClampMin = "0", Units = "s"))
	float AttackTime = 0.05f;

	/** How fast the loudness falls when the sound gets quieter. Higher holds a scream for longer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Microphone", meta = (ClampMin = "0", Units = "s"))
	float ReleaseTime = 0.3f;

	/** Shows an on-screen meter for this component. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Microphone")
	bool bShowDebug = false;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** True if the owning player is controlled on this machine (so this machine's mic is theirs). */
	bool IsLocallyOwned() const;

	/** Called on the audio capture thread with a block of samples. */
	void OnAudioCaptured(const float* Samples, int32 NumFrames, int32 NumChannels);

	void DrawDebugMeter() const;

	TUniquePtr<Audio::FAudioCapture> Capture;

	/** Samples gathered on the audio thread since the last tick. Guarded by PendingLock. */
	FCriticalSection PendingLock;
	double PendingSumSquares = 0.0;
	int64 PendingSampleCount = 0;

	/** The level of the most recent block of audio, in dBFS. Game thread only. */
	float LatestDb = -100.f;

	float SmoothedDb = -100.f;
	float PeakLoudness = 0.f;
	FString DeviceName;
};
