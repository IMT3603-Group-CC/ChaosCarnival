#include "CarouselPlatform.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** How fast a falling ring speeds up, in cm/s². About the same as gravity. */
	constexpr double FallAcceleration = 980.0;

	/** How many times per second a ring blinks before it falls. */
	constexpr double BlinkRate = 3.0;
}

ACarouselPlatform::ACarouselPlatform()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	// The minigame is far away from the board, so make sure every player gets the start time.
	bAlwaysRelevant = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	// Made here rather than in the Blueprint, so every machine has the same floor pieces and players can stand on
	// them online. The Blueprint gives them their meshes.
	for (int32 FloorIndex = 0; FloorIndex <= MaxRings; ++FloorIndex)
	{
		const FName Name = FloorIndex == 0
			? FName(TEXT("CentreDisc"))
			: FName(*FString::Printf(TEXT("Ring%d"), FloorIndex));

		UStaticMeshComponent* Floor = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Floor->SetupAttachment(Root);
		Floor->SetMobility(EComponentMobility::Movable);
		Floor->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Floor->SetCanEverAffectNavigation(false);
		Floors.Add(Floor);
	}
}

/**
 * Starts spinning and dropping rings. Only works on the server, and only once.
 */
void ACarouselPlatform::StartCarousel()
{
	if (!HasAuthority() || IsRunning())
	{
		return;
	}

	StartTime = GetServerTime();
	ForceNetUpdate();
}

int32 ACarouselPlatform::GetRingsLeft() const
{
	const int32 RingCount = GetRingCount();
	if (!IsRunning())
	{
		return RingCount;
	}

	const double Now = GetServerTime();

	int32 RingsLeft = 0;
	for (int32 Ring = 1; Ring <= RingCount; ++Ring)
	{
		if (Now < GetDropTime(Ring))
		{
			++RingsLeft;
		}
	}

	return RingsLeft;
}

float ACarouselPlatform::GetTimeUntilNextDrop() const
{
	const int32 RingsLeft = GetRingsLeft();
	if (!IsRunning() || RingsLeft == 0)
	{
		return -1.f;
	}

	// Rings fall from the outside in, so the outermost ring left is the next to fall.
	return static_cast<float>(GetDropTime(RingsLeft) - GetServerTime());
}

/**
 * Gets the rings ready. The minigame starts the carousel.
 */
void ACarouselPlatform::BeginPlay()
{
	Super::BeginPlay();

	RingStates.Init(ECarouselRingState::Solid, Floors.Num());
	WarningShown.Init(false, Floors.Num());
	StartRotation = GetActorRotation();
}

/**
 * Spins the carousel and updates the rings, from the server's clock.
 */
void ACarouselPlatform::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!IsRunning())
	{
		return;
	}

	const double Now = GetServerTime();
	const double Elapsed = FMath::Max(0.0, Now - StartTime);
	const double Yaw = FMath::Fmod(SpinSpeed * Elapsed, 360.0);
	SetActorRotation(StartRotation + FRotator(0.0, Yaw, 0.0));

	const int32 RingCount = GetRingCount();
	for (int32 Ring = 1; Ring <= RingCount; ++Ring)
	{
		UpdateRing(Ring, Now - GetDropTime(Ring));
	}
}

void ACarouselPlatform::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ACarouselPlatform, StartTime);
}

/**
 * Moves, blinks, drops or hides a ring to match how long it is until it falls.
 *
 * @param RingIndex 1 for the ring next to the centre disc, and so on outwards
 * @param TimeSinceDrop Seconds since the ring started to fall. Negative before it falls.
 */
void ACarouselPlatform::UpdateRing(int32 RingIndex, double TimeSinceDrop)
{
	ECarouselRingState NewState = ECarouselRingState::Solid;
	if (TimeSinceDrop >= FallTime)
	{
		NewState = ECarouselRingState::Gone;
	}
	else if (TimeSinceDrop >= 0.0)
	{
		NewState = ECarouselRingState::Falling;
	}
	else if (TimeSinceDrop >= -WarningTime)
	{
		NewState = ECarouselRingState::Warning;
	}

	const ECarouselRingState OldState = RingStates[RingIndex];
	RingStates[RingIndex] = NewState;

	UStaticMeshComponent* Floor = Floors[RingIndex];

	if (NewState >= ECarouselRingState::Falling && OldState < ECarouselRingState::Falling)
	{
		// Anyone standing on it falls with it.
		Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ShowWarning(RingIndex, false);
		OnRingDropped.Broadcast(RingIndex);
	}

	if (NewState == ECarouselRingState::Gone && OldState != ECarouselRingState::Gone)
	{
		Floor->SetVisibility(false);
	}

	if (NewState == ECarouselRingState::Warning)
	{
		// Blinks between the warning material and its stripes.
		const bool bWarning = FMath::FloorToInt((TimeSinceDrop + WarningTime) * BlinkRate * 2.0) % 2 == 0;
		if (bWarning != WarningShown[RingIndex])
		{
			ShowWarning(RingIndex, bWarning);
		}
	}
	else if (NewState == ECarouselRingState::Falling)
	{
		const double Drop = 0.5 * FallAcceleration * TimeSinceDrop * TimeSinceDrop;
		Floor->SetRelativeLocation(FVector(0.0, 0.0, -Drop));
	}
}

/**
 * Shows a floor piece all in the warning material, or back in its mesh's own materials.
 *
 * @param FloorIndex 0 for the centre disc, 1 or more for a ring
 * @param bWarning True for the warning material, false for its stripes
 */
void ACarouselPlatform::ShowWarning(int32 FloorIndex, bool bWarning)
{
	WarningShown[FloorIndex] = bWarning;

	UStaticMeshComponent* Floor = Floors[FloorIndex];
	if (!bWarning || !WarningMaterial)
	{
		Floor->EmptyOverrideMaterials();
		return;
	}

	for (int32 Slot = 0; Slot < Floor->GetNumMaterials(); ++Slot)
	{
		Floor->SetMaterial(Slot, WarningMaterial);
	}
}

int32 ACarouselPlatform::GetRingCount() const
{
	int32 RingCount = 0;
	while (RingCount < MaxRings && Floors.IsValidIndex(RingCount + 1) && Floors[RingCount + 1]->GetStaticMesh())
	{
		++RingCount;
	}

	return RingCount;
}

double ACarouselPlatform::GetDropTime(int32 RingIndex) const
{
	// The outer ring falls first.
	const int32 Order = GetRingCount() - RingIndex;
	return StartTime + FirstDropDelay + Order * DropInterval;
}

double ACarouselPlatform::GetServerTime() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0;
	}

	if (const AGameStateBase* GameState = World->GetGameState())
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World->GetTimeSeconds();
}
