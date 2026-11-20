#include "RollercoasterCart.h"

#include "Minigames/Rollercoaster/RollercoasterTrack.h"
#include "Algo/BinarySearch.h"
#include "Camera/CameraComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Distance between timetable samples, in cm. Smaller is smoother but costs more memory.
	constexpr float TimetableSpacing = 50.f;

	// Never make more samples than this, however long the track is.
	constexpr int32 MaxTimetableSamples = 20000;

	// How long the camera takes to switch to the cart when the ride starts.
	constexpr float ViewBlendTime = 0.5f;

	// Where the cart model is imported. Until it exists, the cart is a flattened cube.
	const TCHAR* CartModelPath = TEXT("/Game/Minigames/Rollercoaster/Cart/SM_CoasterCart/StaticMeshes/SM_CoasterCart.SM_CoasterCart");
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

	// The cart model, if it has been imported; otherwise a flattened cube as a placeholder.
	// The model's origin is at the bottom of its wheels, so it needs no offset.
	CartMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CartMesh"));
	CartMesh->SetupAttachment(Root);
	CartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static UStaticMesh* const CartModel = LoadObject<UStaticMesh>(nullptr, CartModelPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (CartModel)
	{
		CartMesh->SetStaticMesh(CartModel);
	}
	else
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (CubeMesh.Succeeded())
		{
			CartMesh->SetStaticMesh(CubeMesh.Object);
			CartMesh->SetRelativeLocation(FVector(0.f, 0.f, 25.f));
			CartMesh->SetRelativeScale3D(FVector(2.6f, 1.6f, 0.5f));
		}
	}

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

	BuildTimetable();
	PlaceOnTrack(0.f);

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
	const int32 Index = FMath::Clamp(FMath::FloorToInt(CurrentDistance / SampleSpacing), 0, SampleTimes.Num() - 2);
	const float SampleTime = SampleTimes[Index + 1] - SampleTimes[Index];
	return SampleTime > 0.f ? SampleSpacing / SampleTime : 0.f;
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
		return;
	}

	const float RideTime = GetRideTime();
	if (RideTime < 0.f)
	{
		// Waiting out the start delay.
		return;
	}

	if (!bWasRiding)
	{
		bWasRiding = true;
		if (bViewFromCart)
		{
			ViewFromCart();
		}
	}

	PlaceOnTrack(GetDistanceAtTime(RideTime));

	if (RideTime >= RideDuration && !bFinishedBroadcast && HasAuthority())
	{
		bFinishedBroadcast = true;
		OnRideFinished.Broadcast(this);
	}
}

void ARollercoasterCart::BuildTimetable()
{
	SampleTimes.Reset();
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

	float SpeedSq = FMath::Clamp(FMath::Square(StartSpeed), MinSpeedSq, MaxSpeedSq);
	float PrevHeight = Spline->GetLocationAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World).Z;
	float Time = 0.f;

	for (int32 Step = 1; Step <= NumSteps; ++Step)
	{
		const float Height = Spline->GetLocationAtDistanceAlongSpline(Step * SampleSpacing, ESplineCoordinateSpace::World).Z;
		const float PrevSpeed = FMath::Sqrt(SpeedSq);

		SpeedSq += 2.f * Gravity * (PrevHeight - Height) - 2.f * Friction * SampleSpacing;
		SpeedSq = FMath::Clamp(SpeedSq, MinSpeedSq, MaxSpeedSq);

		// Average speed over the step, so the timing doesn't lag behind changes in speed.
		const float AverageSpeed = 0.5f * (PrevSpeed + FMath::Sqrt(SpeedSq));
		Time += SampleSpacing / AverageSpeed;
		SampleTimes.Add(Time);

		PrevHeight = Height;
	}

	RideDuration = Time;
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
