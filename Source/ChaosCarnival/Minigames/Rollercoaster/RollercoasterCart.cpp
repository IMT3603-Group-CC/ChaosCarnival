#include "RollercoasterCart.h"
#include "Audio/GameSounds.h"

#include "Minigames/Rollercoaster/RollercoasterTrack.h"
#include "Algo/BinarySearch.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"

namespace
{
	// Distance between timetable samples, in cm. Smaller is smoother but costs more memory.
	constexpr float TimetableSpacing = 50.f;

	// Never make more samples than this, however long the track is.
	constexpr int32 MaxTimetableSamples = 20000;

	// How long the camera takes to switch to the cart when the ride starts.
	constexpr float ViewBlendTime = 0.5f;

	// How far ahead to look along the track to measure how sharply it turns, in cm.
	constexpr float TurnProbeDistance = 200.f;

	// Gravity in cm/s², to give sideways pull in g.
	constexpr float OneG = 980.f;

	// How quickly the loops follow changes in speed and turning. Higher follows faster.
	constexpr float SpeedSoundSmoothing = 4.f;
	constexpr float ScreechSmoothing = 6.f;

	// How long the loops take to fade out at the end of the ride, and when it is reset.
	constexpr float EndFadeTime = 0.6f;
	constexpr float ResetFadeTime = 0.2f;

	TSoftObjectPtr<USoundBase> RideSound(const TCHAR* Name)
	{
		return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/Minigames/Rollercoaster/Sounds/%s.%s"), Name, Name)));
	}
}

ARollercoasterCart::ARollercoasterCart()
{
	PrimaryActorTick.bCanEverTick = true;

	// Only RideStartTime is sent; every machine moves the cart itself.
	bReplicates = true;
	SetReplicatingMovement(false);
	bAlwaysRelevant = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// The cart model is set in BP_RollercoasterCart (SM_CoasterCart).
	// Its origin should be at the bottom of its wheels, so it needs no offset.
	CartMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CartMesh"));
	CartMesh->SetupAttachment(Root);
	CartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Behind and above the cart. Lag smooths the camera through sharp turns.
	CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	CameraArm->SetupAttachment(Root);
	CameraArm->SetRelativeLocation(FVector(0.f, 0.f, 150.f));
	CameraArm->SetRelativeRotation(FRotator(-15.f, 0.f, 0.f));
	CameraArm->TargetArmLength = 500.f;
	CameraArm->bDoCollisionTest = false;
	CameraArm->bEnableCameraRotationLag = true;
	CameraArm->CameraRotationLagSpeed = 8.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraArm);

	// The looping ride sounds. Not placed in 3D: every player watches the ride from the cart's camera.
	auto MakeLoopAudio = [this](FName Name)
	{
		UAudioComponent* Audio = CreateDefaultSubobject<UAudioComponent>(Name);
		Audio->SetupAttachment(Root);
		Audio->bAutoActivate = false;
		Audio->bAllowSpatialization = false;
		return Audio;
	};
	RumbleAudio = MakeLoopAudio(TEXT("RumbleAudio"));
	WindAudio = MakeLoopAudio(TEXT("WindAudio"));
	ScreechAudio = MakeLoopAudio(TEXT("ScreechAudio"));

	// Made by scripts/audio/generate_rollercoaster_sounds.py.
	RumbleSound = RideSound(TEXT("S_Coaster_Rumble"));
	WindSound = RideSound(TEXT("S_Coaster_Wind"));
	ScreechSound = RideSound(TEXT("S_Coaster_Screech"));
	LiftClackSound = RideSound(TEXT("S_Coaster_LiftClack"));
	RailClickSound = RideSound(TEXT("S_Coaster_RailClick"));
	ReleaseSound = RideSound(TEXT("S_Coaster_Release"));
	BrakeSound = RideSound(TEXT("S_Coaster_Brake"));

	// Two rows of two, on the seats of SM_CoasterCart, at the height of its floor.
	// Riders face the cart's forward (+X); player characters face their pawn's forward.
	const FRotator SeatRotation = FRotator::ZeroRotator;
	Seats = {
		FTransform(SeatRotation, FVector(49.f, -30.f, 50.f)),
		FTransform(SeatRotation, FVector(49.f, 30.f, 50.f)),
		FTransform(SeatRotation, FVector(-55.f, -30.f, 50.f)),
		FTransform(SeatRotation, FVector(-55.f, 30.f, 50.f)),
	};
}

void ARollercoasterCart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ARollercoasterCart, RideStartTime);
}

void ARollercoasterCart::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Show the cart at the start of the track while editing.
	PlaceOnTrack(0.f);
}

void ARollercoasterCart::BeginPlay()
{
	Super::BeginPlay();

	if (!CartMesh->GetStaticMesh())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: no cart mesh is set. Place BP_RollercoasterCart instead of the C++ class."), *GetName());
	}

	BuildTimetable();
	PlaceOnTrack(0.f);

	if (ShouldPlaySounds())
	{
		for (const TSoftObjectPtr<USoundBase>* Sound : { &RumbleSound, &WindSound, &ScreechSound, &LiftClackSound, &RailClickSound, &ReleaseSound, &BrakeSound })
		{
			if (USoundBase* Loaded = Sound->LoadSynchronous())
			{
				LoadedSounds.Add(Loaded);
			}
			else if (!Sound->IsNull())
			{
				UE_LOG(LogTemp, Warning, TEXT("%s: could not load the ride sound %s."), *GetName(), *Sound->ToString());
			}
		}
	}

	if (bAutoStart && HasAuthority())
	{
		StartRide(AutoStartDelay);
	}
}

/**
 * Starts the ride from the start of the track (server only).
 * @param Delay Seconds to wait before the cart starts moving
 */
void ARollercoasterCart::StartRide(float Delay)
{
	if (!HasAuthority())
	{
		return;
	}

	if (!Track)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: can't start the ride, no Track is set."), *GetName());
		return;
	}

	RideStartTime = GetServerTime() + FMath::Max(0.f, Delay);
	bWasRiding = false;
	bFinishedBroadcast = false;
	OnRep_RideStartTime();
}

void ARollercoasterCart::OnRep_RideStartTime()
{
	if (RideStartTime >= 0.0)
	{
		UGameSounds::PlayCountdown(this, RideStartTime);
	}
}

/**
 * Stops the ride and puts the cart back at the start of the track (server only).
 */
void ARollercoasterCart::ResetRide()
{
	if (!HasAuthority())
	{
		return;
	}

	RideStartTime = -1.0;
	bWasRiding = false;
	bFinishedBroadcast = false;
	PlaceOnTrack(0.f);
}

/**
 * @return Seconds since the cart started moving; negative during the start delay; 0 before the ride starts
 */
float ARollercoasterCart::GetRideTime() const
{
	if (RideStartTime < 0.0)
	{
		return 0.f;
	}
	return static_cast<float>(GetServerTime() - RideStartTime);
}

/**
 * @return true from when the cart starts moving until it reaches the end
 */
bool ARollercoasterCart::IsRiding() const
{
	if (RideStartTime < 0.0)
	{
		return false;
	}
	const float RideTime = GetRideTime();
	return RideTime >= 0.f && RideTime < RideDuration;
}

/**
 * @return true once the cart has reached the end of the track
 */
bool ARollercoasterCart::HasFinishedRide() const
{
	return RideStartTime >= 0.0 && GetRideTime() >= RideDuration;
}

/**
 * @return How far through the ride the cart is, from 0 to 1
 */
float ARollercoasterCart::GetRideProgress() const
{
	if (RideDuration <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(GetRideTime() / RideDuration, 0.f, 1.f);
}

/**
 * @return The cart's speed along the track in cm/s, or 0 when not moving
 */
float ARollercoasterCart::GetCurrentSpeed() const
{
	if (!IsRiding() || SampleTimes.Num() < 2)
	{
		return 0.f;
	}

	// Speed over the timetable sample the cart is in.
	const int32 Index = GetSampleIndex();
	const float SampleTime = SampleTimes[Index + 1] - SampleTimes[Index];
	return SampleTime > 0.f ? SampleSpacing / SampleTime : 0.f;
}

/**
 * @return The timetable sample the cart is in: it is between this sample and the next
 */
int32 ARollercoasterCart::GetSampleIndex() const
{
	return FMath::Clamp(FMath::FloorToInt(CurrentDistance / SampleSpacing), 0, FMath::Max(0, SampleTimes.Num() - 2));
}

/**
 * @return true while the chain lift is pulling the cart up a climb
 */
bool ARollercoasterCart::IsOnChainLift() const
{
	if (!IsRiding() || SampleOnLift.Num() < 2)
	{
		return false;
	}
	return SampleOnLift[GetSampleIndex() + 1];
}

/**
 * @return How hard the turn the cart is in pushes it sideways, in g
 */
float ARollercoasterCart::GetLateralG() const
{
	return IsRiding() ? GetLateralGAt(CurrentDistance, GetCurrentSpeed()) : 0.f;
}

/**
 * Measures how sharply the track turns sideways (relative to the cart, so banking counts) just ahead of a point,
 * and turns that into sideways pull: speed² × curvature.
 *
 * @param Distance How far along the track, in cm
 * @param Speed The cart's speed there, in cm/s
 * @return The sideways pull in g
 */
float ARollercoasterCart::GetLateralGAt(float Distance, float Speed) const
{
	const USplineComponent* Spline = Track ? Track->GetSpline() : nullptr;
	if (!Spline || Speed <= 0.f)
	{
		return 0.f;
	}

	const float Ahead = FMath::Min(Distance + TurnProbeDistance, Spline->GetSplineLength());
	const float Step = Ahead - Distance;
	if (Step < 1.f)
	{
		return 0.f;
	}

	const FVector Right = Spline->GetRightVectorAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
	const FVector DirectionAhead = Spline->GetDirectionAtDistanceAlongSpline(Ahead, ESplineCoordinateSpace::World);
	const float TurnAngle = FMath::Asin(FMath::Min(FMath::Abs(FVector::DotProduct(DirectionAhead, Right)), 1.f));

	return FMath::Square(Speed) * (TurnAngle / Step) / OneG;
}

/**
 * @return How steep the track is where the cart is, from 1 (straight up) to -1 (straight down)
 */
float ARollercoasterCart::GetTrackSlope() const
{
	const USplineComponent* Spline = Track ? Track->GetSpline() : nullptr;
	if (!Spline)
	{
		return 0.f;
	}

	return Spline->GetDirectionAtDistanceAlongSpline(CurrentDistance, ESplineCoordinateSpace::World).Z;
}

/**
 * @param SeatIndex 0 for the first seat
 * @return The seat's transform relative to the cart, or identity if there is no such seat
 */
FTransform ARollercoasterCart::GetSeatTransform(int32 SeatIndex) const
{
	return Seats.IsValidIndex(SeatIndex) ? Seats[SeatIndex] : FTransform::Identity;
}

void ARollercoasterCart::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (RideStartTime < 0.0)
	{
		bWasRiding = false;
		StopRideSounds(false);
		return;
	}

	const float RideTime = GetRideTime();
	if (RideTime < 0.f)
	{
		// Waiting out the start delay.
		StopRideSounds(false);
		return;
	}

	if (!bWasRiding)
	{
		bWasRiding = true;
		if (bViewFromCart)
		{
			ViewFromCart();
		}
		if (RideTime < RideDuration)
		{
			StartRideSounds();
		}
	}

	PlaceOnTrack(GetDistanceAtTime(RideTime));

	if (RideTime < RideDuration)
	{
		UpdateRideSounds(DeltaSeconds);
	}
	else
	{
		StopRideSounds(true);
	}

	if (RideTime >= RideDuration && !bFinishedBroadcast && HasAuthority())
	{
		bFinishedBroadcast = true;
		OnRideFinished.Broadcast(this);
	}
}

void ARollercoasterCart::BuildTimetable()
{
	SampleTimes.Reset();
	SampleOnLift.Reset();
	RideDuration = 0.f;

	const USplineComponent* Spline = Track ? Track->GetSpline() : nullptr;
	const float Length = Spline ? Spline->GetSplineLength() : 0.f;
	if (Length <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const int32 NumSteps = FMath::Clamp(FMath::CeilToInt(Length / TimetableSpacing), 1, MaxTimetableSamples - 1);
	SampleSpacing = Length / NumSteps;

	const float MinSpeedSq = FMath::Square(MinSpeed);
	const float MaxSpeedSq = FMath::Square(FMath::Max(MinSpeed, MaxSpeed));

	// Step along the track, trading height for speed: v² changes by 2·g·(height lost) minus friction.
	SampleTimes.Reserve(NumSteps + 1);
	SampleTimes.Add(0.f);
	SampleOnLift.Reserve(NumSteps + 1);
	SampleOnLift.Add(false);
	int32 LiftSteps = 0;
	int32 ScreechSteps = 0;
	float HardestTurnG = 0.f;

	float SpeedSq = FMath::Clamp(FMath::Square(StartSpeed), MinSpeedSq, MaxSpeedSq);
	float PrevHeight = Spline->GetLocationAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World).Z;
	float Time = 0.f;

	for (int32 Step = 1; Step <= NumSteps; ++Step)
	{
		const float Height = Spline->GetLocationAtDistanceAlongSpline(Step * SampleSpacing, ESplineCoordinateSpace::World).Z;
		const float PrevSpeed = FMath::Sqrt(SpeedSq);

		SpeedSq += 2.f * Gravity * (PrevHeight - Height) - 2.f * Friction * SampleSpacing;

		// The chain lift is pulling when the cart would drop below MinSpeed on a climb.
		const bool bOnLift = SpeedSq < MinSpeedSq && Height > PrevHeight;
		SampleOnLift.Add(bOnLift);
		LiftSteps += bOnLift ? 1 : 0;

		SpeedSq = FMath::Clamp(SpeedSq, MinSpeedSq, MaxSpeedSq);
		const float TurnG = GetLateralGAt(Step * SampleSpacing, FMath::Sqrt(SpeedSq));
		HardestTurnG = FMath::Max(HardestTurnG, TurnG);
		ScreechSteps += TurnG >= ScreechStartG ? 1 : 0;

		// Average speed over the step, so the timing doesn't lag behind changes in speed.
		const float AverageSpeed = 0.5f * (PrevSpeed + FMath::Sqrt(SpeedSq));
		Time += SampleSpacing / AverageSpeed;
		SampleTimes.Add(Time);

		PrevHeight = Height;
	}

	RideDuration = Time;

	// Handy for tuning ScreechStartG: the wheels should only squeal through the sharpest turns.
	UE_LOG(LogTemp, Log, TEXT("%s: the ride takes %.1f s, the chain lift pulls on %.0f%% of the track, the wheels squeal on %.0f%% (from %.1f g), and the hardest turn pulls %.1f g."),
		*GetName(), RideDuration, 100.f * LiftSteps / NumSteps, 100.f * ScreechSteps / NumSteps, ScreechStartG, HardestTurnG);
}

/**
 * @param RideTime Seconds into the ride
 * @return How far along the track the cart is, in cm
 */
float ARollercoasterCart::GetDistanceAtTime(float RideTime) const
{
	if (SampleTimes.Num() < 2 || RideTime <= 0.f)
	{
		return 0.f;
	}
	if (RideTime >= RideDuration)
	{
		return (SampleTimes.Num() - 1) * SampleSpacing;
	}

	// The first sample after RideTime, then blend from the one before it.
	const int32 Upper = FMath::Clamp(static_cast<int32>(Algo::UpperBound(SampleTimes, RideTime)), 1, SampleTimes.Num() - 1);
	const float T0 = SampleTimes[Upper - 1];
	const float T1 = SampleTimes[Upper];
	const float Alpha = T1 > T0 ? (RideTime - T0) / (T1 - T0) : 0.f;
	return (Upper - 1 + Alpha) * SampleSpacing;
}

/**
 * @param Distance How far along the track, in cm
 */
void ARollercoasterCart::PlaceOnTrack(float Distance)
{
	CurrentDistance = Distance;

	const USplineComponent* Spline = Track ? Track->GetSpline() : nullptr;
	if (!Spline)
	{
		return;
	}

	const FTransform OnTrack = Spline->GetTransformAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World, false);
	const FVector Location = OnTrack.GetLocation() + OnTrack.GetRotation().GetUpVector() * HeightAboveTrack;
	SetActorLocationAndRotation(Location, OnTrack.GetRotation());
}

bool ARollercoasterCart::ShouldPlaySounds() const
{
	return GetNetMode() != NM_DedicatedServer;
}

void ARollercoasterCart::StartRideSounds()
{
	if (bRideSoundsPlaying || !ShouldPlaySounds())
	{
		return;
	}

	bRideSoundsPlaying = true;
	bWasOnLift = false;
	LastSoundDistance = CurrentDistance;
	RearClickDistance = -1.f;
	SmoothedSpeed01 = 0.f;
	SmoothedScreech = 0.f;

	PlayOneShot(ReleaseSound, 1.f);
	StartLoop(RumbleAudio, RumbleSound);
	StartLoop(WindAudio, WindSound);
	StartLoop(ScreechAudio, ScreechSound);
}

/**
 * @param DeltaSeconds Time since the last frame
 */
void ARollercoasterCart::UpdateRideSounds(float DeltaSeconds)
{
	if (!bRideSoundsPlaying)
	{
		return;
	}

	// How fast the cart is, from 0 at the chain lift's speed to 1 at top speed.
	const float SpeedRange = MaxSpeed - MinSpeed;
	const float TargetSpeed01 = SpeedRange > 0.f ? FMath::Clamp((GetCurrentSpeed() - MinSpeed) / SpeedRange, 0.f, 1.f) : 0.f;
	SmoothedSpeed01 = FMath::FInterpTo(SmoothedSpeed01, TargetSpeed01, DeltaSeconds, SpeedSoundSmoothing);
	const float Speed01 = SmoothedSpeed01;

	// How hard the wheels squeal, from 0 below ScreechStartG to 1 at ScreechFullG.
	const float TurnG = GetLateralG();
	const float TargetScreech = ScreechFullG > ScreechStartG
		? FMath::Clamp((TurnG - ScreechStartG) / (ScreechFullG - ScreechStartG), 0.f, 1.f)
		: (TurnG >= ScreechStartG ? 1.f : 0.f);
	SmoothedScreech = FMath::FInterpTo(SmoothedScreech, TargetScreech, DeltaSeconds, ScreechSmoothing);

	if (RumbleAudio)
	{
		RumbleAudio->SetVolumeMultiplier(RideVolume * RumbleVolume * FMath::Lerp(0.35f, 1.f, Speed01));
		RumbleAudio->SetPitchMultiplier(FMath::Lerp(0.7f, 1.4f, Speed01));
	}
	if (WindAudio)
	{
		WindAudio->SetVolumeMultiplier(RideVolume * 0.6f * FMath::Square(Speed01));
		WindAudio->SetPitchMultiplier(FMath::Lerp(0.9f, 1.25f, Speed01));
	}
	if (ScreechAudio)
	{
		ScreechAudio->SetVolumeMultiplier(RideVolume * 0.5f * SmoothedScreech);
		ScreechAudio->SetPitchMultiplier(FMath::Lerp(0.95f, 1.1f, Speed01));
	}

	// Clacks on the chain lift and clicks over rail joints go by distance, so they speed up and slow down with the cart.
	const bool bOnLift = IsOnChainLift();
	if (bOnLift != bWasOnLift)
	{
		bWasOnLift = bOnLift;
		LastSoundDistance = CurrentDistance;
		RearClickDistance = -1.f;
	}

	const float RailClickVolume = FMath::Lerp(0.4f, 1.f, Speed01);

	// The back wheels reaching the joint the front wheels just clicked over.
	if (RearClickDistance >= 0.f && CurrentDistance >= RearClickDistance)
	{
		RearClickDistance = -1.f;
		PlayOneShot(RailClickSound, 0.8f * RailClickVolume, 0.08f);
	}

	const float Spacing = bOnLift ? LiftClackSpacing : RailClickSpacing;
	const float Travelled = CurrentDistance - LastSoundDistance;
	if (Spacing > 0.f && Travelled >= Spacing)
	{
		// One sound a frame, however far the cart went. Keep the remainder so the rhythm stays even.
		LastSoundDistance = CurrentDistance - FMath::Fmod(Travelled, Spacing);

		if (bOnLift)
		{
			PlayOneShot(LiftClackSound, 0.8f, 0.05f);
		}
		else
		{
			PlayOneShot(RailClickSound, RailClickVolume, 0.08f);
			if (WheelBase > 0.f)
			{
				RearClickDistance = LastSoundDistance + WheelBase;
			}
		}
	}
}

/**
 * @param bPlayBrakes Also play the brakes
 */
void ARollercoasterCart::StopRideSounds(bool bPlayBrakes)
{
	if (!bRideSoundsPlaying)
	{
		return;
	}
	bRideSoundsPlaying = false;

	const float FadeTime = bPlayBrakes ? EndFadeTime : ResetFadeTime;
	for (UAudioComponent* Audio : { RumbleAudio.Get(), WindAudio.Get(), ScreechAudio.Get() })
	{
		if (Audio)
		{
			Audio->FadeOut(FadeTime, 0.f);
		}
	}

	if (bPlayBrakes)
	{
		PlayOneShot(BrakeSound, 1.f);
	}
}

/**
 * @param Audio The component to play the loop on
 * @param Sound The loop
 */
void ARollercoasterCart::StartLoop(UAudioComponent* Audio, const TSoftObjectPtr<USoundBase>& Sound)
{
	USoundBase* Loaded = Sound.Get();
	if (!Audio || !Loaded)
	{
		return;
	}

	// Imported sounds don't loop until Looping is ticked on the asset; the loops are made to loop here instead.
	if (USoundWave* Wave = Cast<USoundWave>(Loaded))
	{
		Wave->bLooping = true;
	}

	Audio->SetSound(Loaded);
	Audio->SetVolumeMultiplier(0.f);
	Audio->Play();
}

/**
 * @param Sound The sound to play
 * @param Volume Its volume, before RideVolume
 * @param PitchSpread How far the pitch may vary either way, for example 0.05 for ±5%
 */
void ARollercoasterCart::PlayOneShot(const TSoftObjectPtr<USoundBase>& Sound, float Volume, float PitchSpread)
{
	USoundBase* Loaded = Sound.Get();
	if (!Loaded || !ShouldPlaySounds())
	{
		return;
	}

	const float Pitch = 1.f + FMath::FRandRange(-PitchSpread, PitchSpread);
	UGameplayStatics::PlaySound2D(this, Loaded, RideVolume * Volume, Pitch);
}

void ARollercoasterCart::ViewFromCart()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PlayerController = It->Get();
		if (PlayerController && PlayerController->IsLocalController())
		{
			PlayerController->SetViewTargetWithBlend(this, ViewBlendTime);
		}
	}
}

double ARollercoasterCart::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	if (GameState)
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World ? World->GetTimeSeconds() : 0.0;
}
