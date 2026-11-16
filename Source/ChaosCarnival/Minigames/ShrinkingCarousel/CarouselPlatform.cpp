#include "CarouselPlatform.h"

#include "Minigames/MinigameManager.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** A small gap between the floor pieces, so the rings are easy to tell apart. */
	constexpr float RingGap = 6.f;

	/** The most degrees one flat piece of a curved edge covers. Smaller is smoother. */
	constexpr float MaxEdgeStepDegrees = 6.f;

	/** How fast a falling ring speeds up, in cm/s². About the same as gravity. */
	constexpr double FallAcceleration = 980.0;

	/** How many times per second a ring blinks before it falls. */
	constexpr double BlinkRate = 3.0;

	const FName ColorParameter(TEXT("Color"));

	FVector PointAt(float Radius, float AngleDegrees, float Z)
	{
		const float Radians = FMath::DegreesToRadians(AngleDegrees);
		return FVector(Radius * FMath::Cos(Radians), Radius * FMath::Sin(Radians), Z);
	}

	/** The triangles of one stripe colour of a floor piece. */
	struct FFloorMesh
	{
		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;

		int32 AddVertex(const FVector& Position, const FVector& Normal)
		{
			Normals.Add(Normal);
			UVs.Add(FVector2D(Position.X, Position.Y) / 100.0);
			return Vertices.Add(Position);
		}

		/** Adds a triangle that is seen from the side Facing points to. */
		void AddTriangle(int32 A, int32 B, int32 C, const FVector& Facing)
		{
			// Unreal draws a triangle on the side (C - A) x (B - A) points to.
			const FVector Front = FVector::CrossProduct(Vertices[C] - Vertices[A], Vertices[B] - Vertices[A]);
			if (FVector::DotProduct(Front, Facing) < 0.0)
			{
				Swap(B, C);
			}

			Triangles.Append({A, B, C});
		}

		/** Adds a flat triangle face. */
		void AddFlatTriangle(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& Normal)
		{
			AddTriangle(AddVertex(P0, Normal), AddVertex(P1, Normal), AddVertex(P2, Normal), Normal);
		}

		/** Adds a flat face with four corners, given in order around its edge. */
		void AddFlatQuad(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FVector& Normal)
		{
			const int32 V0 = AddVertex(P0, Normal);
			const int32 V1 = AddVertex(P1, Normal);
			const int32 V2 = AddVertex(P2, Normal);
			const int32 V3 = AddVertex(P3, Normal);
			AddTriangle(V0, V1, V2, Normal);
			AddTriangle(V0, V2, V3, Normal);
		}

		/**
		 * Adds a piece of a curved edge, shaded smoothly.
		 *
		 * @param Radius How far the edge is from the centre
		 * @param Angle0 Where the piece starts, in degrees
		 * @param Angle1 Where the piece ends, in degrees
		 * @param Top The height of the top of the floor
		 * @param Bottom The height of the bottom of the floor
		 * @param Outwards 1 for the outer edge, which faces away from the centre; -1 for the edge around the hole
		 */
		void AddCurvedEdge(float Radius, float Angle0, float Angle1, float Top, float Bottom, float Outwards)
		{
			const FVector Normal0 = PointAt(1.f, Angle0, 0.f) * Outwards;
			const FVector Normal1 = PointAt(1.f, Angle1, 0.f) * Outwards;

			const int32 V0 = AddVertex(PointAt(Radius, Angle0, Top), Normal0);
			const int32 V1 = AddVertex(PointAt(Radius, Angle1, Top), Normal1);
			const int32 V2 = AddVertex(PointAt(Radius, Angle1, Bottom), Normal1);
			const int32 V3 = AddVertex(PointAt(Radius, Angle0, Bottom), Normal0);

			const FVector Facing = PointAt(1.f, (Angle0 + Angle1) * 0.5f, 0.f) * Outwards;
			AddTriangle(V0, V1, V2, Facing);
			AddTriangle(V0, V2, V3, Facing);
		}
	};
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

	// Made here rather than when built, so every machine has the same floor pieces and players can stand on them online.
	for (int32 FloorIndex = 0; FloorIndex <= MaxRings; ++FloorIndex)
	{
		const FName Name = FloorIndex == 0
			? FName(TEXT("CentreDisc"))
			: FName(*FString::Printf(TEXT("Ring%d"), FloorIndex));

		UProceduralMeshComponent* Floor = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		Floor->SetupAttachment(Root);
		Floor->bUseComplexAsSimpleCollision = false;
		Floor->bUseAsyncCooking = false;
		Floor->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Floor->SetCanEverAffectNavigation(false);
		Floors.Add(Floor);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicShapeMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")
	);
	Material = BasicShapeMaterial.Object;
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

float ACarouselPlatform::GetStandingRadius() const
{
	return CentreRadius + GetRingsLeft() * RingWidth;
}

void ACarouselPlatform::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	BuildFloors();
}

/**
 * Builds the floor, and starts the carousel by itself when the level is played on its own.
 */
void ACarouselPlatform::BeginPlay()
{
	Super::BeginPlay();

	// Built again here in case the level was loaded without building it.
	BuildFloors();
	StartRotation = GetActorRotation();

	// Played on its own to test the arena. In the game, the minigame starts the carousel.
	if (HasAuthority() && !HasMinigameManager())
	{
		GetWorldTimerManager().SetTimer(
			TestStartTimer,
			this,
			&ACarouselPlatform::StartCarousel,
			FMath::Max(TestStartDelay, 0.01f),
			false
		);
	}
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
 * Makes the meshes, colours and collision of the centre disc and the rings.
 */
void ACarouselPlatform::BuildFloors()
{
	RingStates.Init(ECarouselRingState::Solid, Floors.Num());
	WarningShown.Init(false, Floors.Num());
	FloorMaterials.Reset();

	for (int32 FloorIndex = 0; FloorIndex < Floors.Num(); ++FloorIndex)
	{
		FloorMaterials.Add(Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr);
		FloorMaterials.Add(Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr);

		UProceduralMeshComponent* Floor = Floors[FloorIndex];
		Floor->SetRelativeLocation(FVector::ZeroVector);

		const bool bUsed = FloorIndex <= RingCount;
		Floor->SetVisibility(bUsed);
		Floor->SetCollisionEnabled(bUsed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);

		if (!bUsed)
		{
			Floor->ClearAllMeshSections();
			Floor->ClearCollisionConvexMeshes();
			continue;
		}

		const float InnerRadius = FloorIndex == 0
			? 0.f
			: CentreRadius + (FloorIndex - 1) * RingWidth + RingGap * 0.5f;

		const float OuterRadius = CentreRadius + FloorIndex * RingWidth - RingGap * 0.5f;

		BuildFloor(FloorIndex, InnerRadius, OuterRadius);
		SetFloorColors(FloorIndex, false);
	}
}

/**
 * Makes one floor piece out of stripes. Each stripe is one convex collision piece, so players can stand on it.
 *
 * @param FloorIndex 0 for the centre disc, 1 or more for a ring
 * @param InnerRadius The radius of the hole in the middle, 0 for the centre disc
 * @param OuterRadius The radius of the outer edge
 */
void ACarouselPlatform::BuildFloor(int32 FloorIndex, float InnerRadius, float OuterRadius)
{
	UProceduralMeshComponent* Floor = Floors[FloorIndex];

	const float Top = Thickness * 0.5f;
	const float Bottom = -Top;
	const bool bHasHole = InnerRadius > 0.f;

	const float StripeAngle = 360.f / StripeCount;
	const int32 StepsPerStripe = FMath::Max(1, FMath::CeilToInt(StripeAngle / MaxEdgeStepDegrees));
	const float StepAngle = StripeAngle / StepsPerStripe;

	FFloorMesh Meshes[2];
	TArray<TArray<FVector>> CollisionPieces;

	for (int32 Stripe = 0; Stripe < StripeCount; ++Stripe)
	{
		// Neighbouring floor pieces start on different colours, like a chessboard.
		FFloorMesh& Mesh = Meshes[(Stripe + FloorIndex) % 2];
		TArray<FVector>& CollisionPiece = CollisionPieces.AddDefaulted_GetRef();

		const float StripeStart = Stripe * StripeAngle;
		const float StripeEnd = StripeStart + StripeAngle;

		for (int32 Step = 0; Step < StepsPerStripe; ++Step)
		{
			const float Angle0 = StripeStart + Step * StepAngle;
			const float Angle1 = Angle0 + StepAngle;

			if (bHasHole)
			{
				Mesh.AddFlatQuad(
					PointAt(InnerRadius, Angle0, Top),
					PointAt(OuterRadius, Angle0, Top),
					PointAt(OuterRadius, Angle1, Top),
					PointAt(InnerRadius, Angle1, Top),
					FVector::UpVector
				);
				Mesh.AddFlatQuad(
					PointAt(InnerRadius, Angle0, Bottom),
					PointAt(OuterRadius, Angle0, Bottom),
					PointAt(OuterRadius, Angle1, Bottom),
					PointAt(InnerRadius, Angle1, Bottom),
					FVector::DownVector
				);
				Mesh.AddCurvedEdge(InnerRadius, Angle0, Angle1, Top, Bottom, -1.f);
			}
			else
			{
				Mesh.AddFlatTriangle(
					FVector(0.0, 0.0, Top),
					PointAt(OuterRadius, Angle0, Top),
					PointAt(OuterRadius, Angle1, Top),
					FVector::UpVector
				);
				Mesh.AddFlatTriangle(
					FVector(0.0, 0.0, Bottom),
					PointAt(OuterRadius, Angle0, Bottom),
					PointAt(OuterRadius, Angle1, Bottom),
					FVector::DownVector
				);
			}

			Mesh.AddCurvedEdge(OuterRadius, Angle0, Angle1, Top, Bottom, 1.f);

			// The collision follows the outer curve, so players fall exactly at the edge.
			CollisionPiece.Add(PointAt(OuterRadius, Angle0, Top));
			CollisionPiece.Add(PointAt(OuterRadius, Angle0, Bottom));
		}

		CollisionPiece.Add(PointAt(OuterRadius, StripeEnd, Top));
		CollisionPiece.Add(PointAt(OuterRadius, StripeEnd, Bottom));

		// The inner side is cut straight across to keep the piece convex. It only overlaps the floor piece inside it,
		// which always falls after this one.
		if (bHasHole)
		{
			CollisionPiece.Add(PointAt(InnerRadius, StripeStart, Top));
			CollisionPiece.Add(PointAt(InnerRadius, StripeStart, Bottom));
			CollisionPiece.Add(PointAt(InnerRadius, StripeEnd, Top));
			CollisionPiece.Add(PointAt(InnerRadius, StripeEnd, Bottom));
		}
		else
		{
			CollisionPiece.Add(FVector(0.0, 0.0, Top));
			CollisionPiece.Add(FVector(0.0, 0.0, Bottom));
		}
	}

	Floor->ClearAllMeshSections();

	for (int32 Section = 0; Section < 2; ++Section)
	{
		Floor->CreateMeshSection_LinearColor(
			Section,
			Meshes[Section].Vertices,
			Meshes[Section].Triangles,
			Meshes[Section].Normals,
			Meshes[Section].UVs,
			TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(),
			false
		);
		Floor->SetMaterial(Section, FloorMaterials[FloorIndex * 2 + Section]);
	}

	Floor->SetCollisionConvexMeshes(CollisionPieces);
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

	UProceduralMeshComponent* Floor = Floors[RingIndex];

	if (NewState >= ECarouselRingState::Falling && OldState < ECarouselRingState::Falling)
	{
		// Anyone standing on it falls with it.
		Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SetFloorColors(RingIndex, false);
		OnRingDropped.Broadcast(RingIndex);
	}

	if (NewState == ECarouselRingState::Gone && OldState != ECarouselRingState::Gone)
	{
		Floor->SetVisibility(false);
	}

	if (NewState == ECarouselRingState::Warning)
	{
		// Blinks between the warning colour and its stripes.
		const bool bWarning = FMath::FloorToInt((TimeSinceDrop + WarningTime) * BlinkRate * 2.0) % 2 == 0;
		if (bWarning != WarningShown[RingIndex])
		{
			SetFloorColors(RingIndex, bWarning);
		}
	}
	else if (NewState == ECarouselRingState::Falling)
	{
		const double Drop = 0.5 * FallAcceleration * TimeSinceDrop * TimeSinceDrop;
		Floor->SetRelativeLocation(FVector(0.0, 0.0, -Drop));
	}
}

/**
 * Sets the colours of a floor piece.
 *
 * @param FloorIndex 0 for the centre disc, 1 or more for a ring
 * @param bWarning True to paint it all in the warning colour, false for its stripes
 */
void ACarouselPlatform::SetFloorColors(int32 FloorIndex, bool bWarning)
{
	WarningShown[FloorIndex] = bWarning;

	UMaterialInstanceDynamic* MaterialA = FloorMaterials[FloorIndex * 2];
	UMaterialInstanceDynamic* MaterialB = FloorMaterials[FloorIndex * 2 + 1];

	if (MaterialA)
	{
		MaterialA->SetVectorParameterValue(ColorParameter, bWarning ? WarningColor : StripeColorA);
	}

	if (MaterialB)
	{
		MaterialB->SetVectorParameterValue(ColorParameter, bWarning ? WarningColor : StripeColorB);
	}
}

double ACarouselPlatform::GetDropTime(int32 RingIndex) const
{
	// The outer ring falls first.
	const int32 Order = RingCount - RingIndex;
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

bool ACarouselPlatform::HasMinigameManager() const
{
	return static_cast<bool>(TActorIterator<AMinigameManager>(GetWorld()));
}
