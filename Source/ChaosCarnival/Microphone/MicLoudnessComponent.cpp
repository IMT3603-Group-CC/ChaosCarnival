#include "MicLoudnessComponent.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeLock.h"

DEFINE_LOG_CATEGORY(LogMicLoudness);

namespace
{
	// The quietest level we report. Digital silence would otherwise be minus infinity.
	constexpr float MinDb = -100.f;

	// Audio frames per capture callback. About 21 ms at 48 kHz.
	constexpr uint32 FramesPerCallback = 1024;

	// Width of the on-screen debug meter, in characters.
	constexpr int32 MeterWidth = 30;

	// Marks the component made by cc.Mic.Test, so the command can find and remove it again.
	const FName TestComponentTag(TEXT("MicLoudnessTest"));

	TAutoConsoleVariable<float> CVarFakeLoudness(
		TEXT("cc.Mic.FakeLoudness"),
		-1.f,
		TEXT("Pretends every microphone is this loud (0-1). -1 uses the real microphone."),
		ECVF_Cheat
	);

	TAutoConsoleVariable<bool> CVarShowDebug(
		TEXT("cc.Mic.ShowDebug"),
		false,
		TEXT("Shows an on-screen meter for every microphone component."),
		ECVF_Cheat
	);

	/** Adds a mic meter to the local player, or removes it if it is already there. */
	void ToggleMicTest(UWorld* World)
	{
		APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		if (!PlayerController || !PlayerController->IsLocalController())
		{
			UE_LOG(LogMicLoudness, Warning, TEXT("cc.Mic.Test: no local player to attach a microphone to."));
			return;
		}

		TInlineComponentArray<UMicLoudnessComponent*> Existing(PlayerController);
		for (UMicLoudnessComponent* Mic : Existing)
		{
			if (Mic->ComponentHasTag(TestComponentTag))
			{
				Mic->DestroyComponent();
				UE_LOG(LogMicLoudness, Log, TEXT("cc.Mic.Test: microphone test stopped."));
				return;
			}
		}

		UMicLoudnessComponent* Mic = NewObject<UMicLoudnessComponent>(PlayerController);
		Mic->ComponentTags.Add(TestComponentTag);
		Mic->bShowDebug = true;
		Mic->RegisterComponent();
		Mic->StartCapture();
	}

	FAutoConsoleCommandWithWorld MicTestCommand(
		TEXT("cc.Mic.Test"),
		TEXT("Toggles an on-screen microphone meter on the local player."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&ToggleMicTest),
		ECVF_Cheat
	);
}

UMicLoudnessComponent::UMicLoudnessComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

UMicLoudnessComponent::~UMicLoudnessComponent()
{
	// Normally closed in EndPlay. Make sure the audio thread can never call into a deleted component.
	if (Capture.IsValid())
	{
		Capture->AbortStream();
	}
}

void UMicLoudnessComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bStartOnBeginPlay)
	{
		StartCapture();
	}
}

void UMicLoudnessComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopCapture();

	Super::EndPlay(EndPlayReason);
}

/**
 * Opens the default microphone and starts measuring.
 * @return true if capturing; false if the owner isn't controlled on this machine or no mic could be opened
 */
bool UMicLoudnessComponent::StartCapture()
{
	if (IsCapturing())
	{
		return true;
	}

	if (!IsLocallyOwned())
	{
		UE_LOG(LogMicLoudness, Verbose, TEXT("%s: not starting the microphone, the owner isn't controlled on this machine."), *GetPathName());
		return false;
	}

	Capture = MakeUnique<Audio::FAudioCapture>();

	Audio::FCaptureDeviceInfo DeviceInfo;
	if (!Capture->GetCaptureDeviceInfo(DeviceInfo))
	{
		UE_LOG(LogMicLoudness, Warning, TEXT("No microphone found."));
		Capture.Reset();
		return false;
	}

	// Default device, its own channel count and sample rate, 32-bit float samples.
	const Audio::FAudioCaptureDeviceParams Params;

	Audio::FOnAudioCaptureFunction OnCapture =
		[this](const void* InAudio, int32 NumFrames, int32 NumChannels, int32 /*SampleRate*/, double /*StreamTime*/, bool /*bOverflow*/)
		{
			OnAudioCaptured(static_cast<const float*>(InAudio), NumFrames, NumChannels);
		};

	if (!Capture->OpenAudioCaptureStream(Params, MoveTemp(OnCapture), FramesPerCallback))
	{
		UE_LOG(LogMicLoudness, Warning, TEXT("Could not open microphone '%s'."), *DeviceInfo.DeviceName);
		Capture.Reset();
		return false;
	}

	if (!Capture->StartStream())
	{
		UE_LOG(LogMicLoudness, Warning, TEXT("Could not start microphone '%s'."), *DeviceInfo.DeviceName);
		Capture->CloseStream();
		Capture.Reset();
		return false;
	}

	{
		FScopeLock Lock(&PendingLock);
		PendingSumSquares = 0.0;
		PendingSampleCount = 0;
	}

	DeviceName = DeviceInfo.DeviceName;
	LatestDb = MinDb;
	SmoothedDb = MinDb;
	PeakLoudness = 0.f;
	SetComponentTickEnabled(true);

	UE_LOG(LogMicLoudness, Log, TEXT("Listening to microphone '%s' (%d channels, %d Hz)."),
		*DeviceName, DeviceInfo.InputChannels, DeviceInfo.PreferredSampleRate);
	return true;
}

/**
 * Stops measuring and closes the microphone.
 */
void UMicLoudnessComponent::StopCapture()
{
	if (!Capture.IsValid())
	{
		return;
	}

	// Closing waits for the audio thread, so no callback runs after this.
	Capture->StopStream();
	Capture->CloseStream();
	Capture.Reset();

	SetComponentTickEnabled(false);
	DeviceName.Reset();
	LatestDb = MinDb;
	SmoothedDb = MinDb;
}

/**
 * @return true while the microphone is open and being measured
 */
bool UMicLoudnessComponent::IsCapturing() const
{
	return Capture.IsValid() && Capture->IsCapturing();
}

/**
 * @return The current smoothed loudness from 0 to 1, or the cc.Mic.FakeLoudness value if it is set
 */
float UMicLoudnessComponent::GetLoudness() const
{
	const float Fake = CVarFakeLoudness.GetValueOnGameThread();
	if (Fake >= 0.f)
	{
		return FMath::Clamp(Fake, 0.f, 1.f);
	}

	if (LoudDb <= SilenceDb)
	{
		return SmoothedDb >= LoudDb ? 1.f : 0.f;
	}

	return FMath::Clamp((SmoothedDb - SilenceDb) / (LoudDb - SilenceDb), 0.f, 1.f);
}

void UMicLoudnessComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	double SumSquares;
	int64 SampleCount;
	{
		FScopeLock Lock(&PendingLock);
		SumSquares = PendingSumSquares;
		SampleCount = PendingSampleCount;
		PendingSumSquares = 0.0;
		PendingSampleCount = 0;
	}

	// The mic delivers a block every ~20 ms, so at high frame rates some ticks get nothing new.
	// Those keep the previous block's level.
	if (SampleCount > 0)
	{
		const double Rms = FMath::Sqrt(SumSquares / static_cast<double>(SampleCount));
		LatestDb = FMath::Max(MinDb, 20.f * static_cast<float>(FMath::LogX(10.0, FMath::Max(Rms, 1e-10))));
	}

	// One-pole smoothing, rising and falling at different speeds.
	const float TimeConstant = LatestDb > SmoothedDb ? AttackTime : ReleaseTime;
	const float Alpha = TimeConstant > 0.f ? 1.f - FMath::Exp(-DeltaTime / TimeConstant) : 1.f;
	SmoothedDb += (LatestDb - SmoothedDb) * Alpha;

	PeakLoudness = FMath::Max(PeakLoudness, GetLoudness());

	if (bShowDebug || CVarShowDebug.GetValueOnGameThread())
	{
		DrawDebugMeter();
	}
}

/**
 * @return true if the owning player is controlled on this machine
 */
bool UMicLoudnessComponent::IsLocallyOwned() const
{
	const AActor* Owner = GetOwner();
	if (const APlayerController* PlayerController = Cast<APlayerController>(Owner))
	{
		return PlayerController->IsLocalController();
	}
	if (const APawn* Pawn = Cast<APawn>(Owner))
	{
		return Pawn->IsLocallyControlled();
	}
	return GetNetMode() != NM_DedicatedServer;
}

/**
 * Adds a block of samples to the running total (audio capture thread).
 * @param Samples Interleaved 32-bit float samples
 * @param NumFrames Samples per channel
 * @param NumChannels Channels in the block
 */
void UMicLoudnessComponent::OnAudioCaptured(const float* Samples, int32 NumFrames, int32 NumChannels)
{
	if (!Samples || NumFrames <= 0 || NumChannels <= 0)
	{
		return;
	}

	const int64 NumSamples = static_cast<int64>(NumFrames) * NumChannels;
	double SumSquares = 0.0;
	for (int64 Index = 0; Index < NumSamples; ++Index)
	{
		const double Sample = Samples[Index];
		SumSquares += Sample * Sample;
	}

	FScopeLock Lock(&PendingLock);
	PendingSumSquares += SumSquares;
	PendingSampleCount += NumSamples;
}

void UMicLoudnessComponent::DrawDebugMeter() const
{
	if (!GEngine)
	{
		return;
	}

	const float Loudness = GetLoudness();
	const int32 Filled = FMath::Clamp(FMath::RoundToInt(Loudness * MeterWidth), 0, MeterWidth);
	const FString Bar = FString::ChrN(Filled, TEXT('#')) + FString::ChrN(MeterWidth - Filled, TEXT('-'));
	const bool bFake = CVarFakeLoudness.GetValueOnGameThread() >= 0.f;

	const FString Text = FString::Printf(TEXT("Mic [%s] %.2f  %6.1f dB  peak %.2f  %s%s"),
		*Bar, Loudness, SmoothedDb, PeakLoudness, *DeviceName, bFake ? TEXT("  (FAKE)") : TEXT(""));

	const FColor Color = Loudness > 0.8f ? FColor::Red : (Loudness > 0.4f ? FColor::Yellow : FColor::Green);

	// Keyed by component, so each tick replaces the previous line instead of adding a new one.
	GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.1f, Color, Text);
}
