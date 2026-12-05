#include "RollercoasterTrack.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// Never make more of any one thing than this, so a tiny spacing can't freeze the editor.
	constexpr int32 MaxCount = 4000;

	// No pillars where the track leans more than this, e.g. upside down in a loop.
	constexpr float MinUpForPillar = 0.3f;

	/** Gets a mesh's size, never 0 on any axis, so it is safe to divide by. */
	FVector GetMeshSize(const UStaticMesh* Mesh)
	{
		return Mesh->GetBoundingBox().GetSize().ComponentMax(FVector(KINDA_SMALL_NUMBER));
	}

	/** Gets the middle of a mesh's bounds, relative to its origin. Used to centre meshes whose origin isn't in the middle. */
	FVector GetMeshCentre(const UStaticMesh* Mesh)
	{
		return Mesh->GetBoundingBox().GetCenter();
	}
}

ARollercoasterTrack::ARollercoasterTrack()
{
	PrimaryActorTick.bCanEverTick = false;

	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	SetRootComponent(Spline);

	// A gentle starting shape: up a hill and down again.
	Spline->ClearSplinePoints(false);
	Spline->AddSplinePoint(FVector(0.f, 0.f, 0.f), ESplineCoordinateSpace::Local, false);
	Spline->AddSplinePoint(FVector(1500.f, 0.f, 800.f), ESplineCoordinateSpace::Local, false);
	Spline->AddSplinePoint(FVector(3000.f, 0.f, 0.f), ESplineCoordinateSpace::Local, false);
	Spline->AddSplinePoint(FVector(4500.f, 0.f, 200.f), ESplineCoordinateSpace::Local, false);
	Spline->UpdateSpline();
}

/**
 * @return The length of the track in cm
 */
float ARollercoasterTrack::GetTrackLength() const
{
	return Spline ? Spline->GetSplineLength() : 0.f;
}

/**
 * @return true if the end of the track joins the start
 */
bool ARollercoasterTrack::IsClosedLoop() const
{
	return Spline && Spline->IsClosedLoop();
}

void ARollercoasterTrack::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	RebuildTrack();
}

void ARollercoasterTrack::BeginPlay()
{
	Super::BeginPlay();

	RebuildTrack();
}

void ARollercoasterTrack::RebuildTrack()
{
	ClearTrack();

	if (GetTrackLength() <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	BuildRails();
	BuildExtraMesh();
	BuildTies();
	BuildPillars();
}

void ARollercoasterTrack::CopyShape()
{
	if (!CopyShapeFrom || CopyShapeFrom == this)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: pick another track in Copy Shape From first."), *GetName());
		return;
	}

	const USplineComponent* Source = CopyShapeFrom->GetSpline();
	if (!Source)
	{
		return;
	}

	Modify();
	Spline->Modify();

	SetActorTransform(CopyShapeFrom->GetActorTransform());

	TArray<FSplinePoint> Points;
	for (int32 Index = 0; Index < Source->GetNumberOfSplinePoints(); ++Index)
	{
		Points.Add(Source->GetSplinePointAt(Index, ESplineCoordinateSpace::Local));
	}

	Spline->ClearSplinePoints(false);
	Spline->AddPoints(Points, false);
	Spline->SetClosedLoop(Source->IsClosedLoop(), false);

	// Keep this shape when a Blueprint's construction script runs again, instead of going back to the default one.
	Spline->bSplineHasBeenEdited = true;
	Spline->UpdateSpline();

	RebuildTrack();
}

void ARollercoasterTrack::ClearTrack()
{
	for (UPrimitiveComponent* Component : Generated)
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
	}
	Generated.Reset();
}

void ARollercoasterTrack::BuildRails()
{
	if (!RailMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: no Rail Mesh is set, so there are no rails. Place BP_RollercoasterTrack instead of the C++ class."), *GetName());
		return;
	}

	// Stretch the mesh across the track to the rail's thickness, and centre it on the rail's line.
	// A spline mesh's sideways and up axes depend on which axis runs along the track.
	const FVector Size = GetMeshSize(RailMesh);
	const FVector Centre = GetMeshCentre(RailMesh);
	FVector2D CrossSize(Size.Y, Size.Z);
	FVector2D CrossCentre(Centre.Y, Centre.Z);
	if (RailMeshAxis == ESplineMeshAxis::Y)
	{
		CrossSize = FVector2D(Size.Z, Size.X);
		CrossCentre = FVector2D(Centre.Z, Centre.X);
	}
	else if (RailMeshAxis == ESplineMeshAxis::Z)
	{
		CrossSize = FVector2D(Size.X, Size.Y);
		CrossCentre = FVector2D(Centre.X, Centre.Y);
	}
	const FVector2D CrossScale = FVector2D(RailRadius * 2.f) / CrossSize;
	const FVector2D CrossOffset = -CrossCentre * CrossScale;

	const float HalfGauge = RailGauge * 0.5f;
	AddBentMesh(RailMesh, RailMaterial, RailMeshAxis, CrossScale, CrossOffset, -HalfGauge, RailSegmentLength);
	AddBentMesh(RailMesh, RailMaterial, RailMeshAxis, CrossScale, CrossOffset, HalfGauge, RailSegmentLength);
}

void ARollercoasterTrack::BuildExtraMesh()
{
	if (!TrackMesh)
	{
		return;
	}

	const float PieceLength = FMath::Max(TrackMesh->GetBoundingBox().GetSize().X, 10.f);
	AddBentMesh(TrackMesh, TrackMaterial, ESplineMeshAxis::X, TrackMeshScale, FVector2D::ZeroVector, 0.f, PieceLength);
}

void ARollercoasterTrack::BuildTies()
{
	if (TieSpacing <= 0.f)
	{
		return;
	}

	if (!TieMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: no Tie Mesh is set, so there are no ties."), *GetName());
		return;
	}

	UInstancedStaticMeshComponent* Ties = AddInstancedMesh(TieMesh, TieMaterial);

	// Stretch the mesh to the tie size, and centre it under the track.
	const FVector Scale = TieSize / GetMeshSize(TieMesh);
	const FVector CentreOffset = -GetMeshCentre(TieMesh) * Scale;

	// Under the rails: down by the rail's radius plus half the tie's thickness.
	const float Drop = RailRadius + TieSize.Z * 0.5f;

	const float Length = GetTrackLength();
	const int32 Count = FMath::Clamp(FMath::FloorToInt(Length / TieSpacing), 1, MaxCount);
	const float Spacing = Length / Count;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		// Offset by half a spacing so a closed track doesn't get two ties at the seam.
		const float Distance = (Index + 0.5f) * Spacing;
		const FTransform OnTrack = Spline->GetTransformAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::Local, false);
		const FVector Location = OnTrack.GetLocation() - OnTrack.GetRotation().GetUpVector() * Drop
			+ OnTrack.GetRotation().RotateVector(CentreOffset);

		Ties->AddInstance(FTransform(OnTrack.GetRotation(), Location, Scale), false);
	}
}

void ARollercoasterTrack::BuildPillars()
{
	UWorld* World = GetWorld();
	if (PillarSpacing <= 0.f || !World)
	{
		return;
	}

	if (!PillarMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: no Pillar Mesh is set, so there are no pillars."), *GetName());
		return;
	}

	UInstancedStaticMeshComponent* Pillars = AddInstancedMesh(PillarMesh, PillarMaterial);

	const FVector MeshSize = GetMeshSize(PillarMesh);
	const FVector MeshCentre = GetMeshCentre(PillarMesh);
	const float BelowTies = RailRadius + TieSize.Z;

	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(RollercoasterPillar), false, this);

	const float Length = GetTrackLength();
	const int32 Count = FMath::Clamp(FMath::FloorToInt(Length / PillarSpacing), 1, MaxCount);
	const float Spacing = Length / Count;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Distance = (Index + 0.5f) * Spacing;
		const FTransform OnTrack = Spline->GetTransformAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World, false);

		// Skip steep banks and upside-down parts, where a pillar would poke through the track.
		const FVector Up = OnTrack.GetRotation().GetUpVector();
		if (Up.Z < MinUpForPillar)
		{
			continue;
		}

		const FVector Top = OnTrack.GetLocation() - Up * BelowTies;

		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Top, Top - FVector(0.f, 0.f, MaxPillarHeight), ECC_WorldStatic, TraceParams))
		{
			continue;
		}

		const float Height = Top.Z - Hit.ImpactPoint.Z;
		if (Height < MinPillarHeight)
		{
			continue;
		}

		// Stretch the mesh to the height and thickness, and put its middle halfway down.
		const FVector Middle(Top.X, Top.Y, Hit.ImpactPoint.Z + Height * 0.5f);
		const FVector Scale(PillarRadius * 2.f / MeshSize.X, PillarRadius * 2.f / MeshSize.Y, Height / MeshSize.Z);

		Pillars->AddInstance(FTransform(FQuat::Identity, Middle - MeshCentre * Scale, Scale), true);
	}
}

/**
 * Lays one mesh along the spline as a chain of bent pieces.
 */
void ARollercoasterTrack::AddBentMesh(UStaticMesh* Mesh, UMaterialInterface* Material, uint8 ForwardAxis, const FVector2D& CrossScale, const FVector2D& CrossOffset, float SideOffset, float PieceLength)
{
	if (!Mesh)
	{
		return;
	}

	const float Length = GetTrackLength();

	// Round to a whole number of pieces and stretch them a little so they fill the track exactly.
	const int32 NumPieces = FMath::Clamp(FMath::RoundToInt(Length / FMath::Max(PieceLength, 1.f)), 1, MaxCount);
	const float StretchedLength = Length / NumPieces;

	auto PointAt = [this, SideOffset](float Distance, FVector& OutPos, FVector& OutDir, FVector& OutUp)
	{
		const FTransform OnTrack = Spline->GetTransformAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::Local, false);
		const FQuat Rotation = OnTrack.GetRotation();
		OutPos = OnTrack.GetLocation() + Rotation.GetRightVector() * SideOffset;
		OutDir = Rotation.GetForwardVector();
		OutUp = Rotation.GetUpVector();
	};

	for (int32 Index = 0; Index < NumPieces; ++Index)
	{
		FVector StartPos, StartDir, StartUp, EndPos, EndDir, EndUp;
		PointAt(Index * StretchedLength, StartPos, StartDir, StartUp);
		PointAt((Index + 1) * StretchedLength, EndPos, EndDir, EndUp);

		// Offset rails are longer on the outside of a curve, so size the tangents by the real distance.
		const float PieceSpan = FVector::Dist(StartPos, EndPos);

		USplineMeshComponent* Piece = NewObject<USplineMeshComponent>(this, NAME_None, RF_Transient);
		Piece->SetStaticMesh(Mesh);
		if (Material)
		{
			Piece->SetMaterial(0, Material);
		}
		Piece->SetForwardAxis(static_cast<ESplineMeshAxis::Type>(ForwardAxis), false);
		Piece->SetStartScale(CrossScale, false);
		Piece->SetEndScale(CrossScale, false);
		Piece->SetStartOffset(CrossOffset, false);
		Piece->SetEndOffset(CrossOffset, false);

		// Orient the piece by the spline's own up direction, so banked turns and loops don't twist.
		// The piece's frame is built from SplineUpDir; the end roll makes up the difference at the far end.
		Piece->SetSplineUpDir(StartUp, false);
		Piece->SetStartAndEnd(StartPos, StartDir * PieceSpan, EndPos, EndDir * PieceSpan, false);
		Piece->SetStartRoll(0.f, false);

		const FVector ProjectedUp = FVector::VectorPlaneProject(StartUp, EndDir).GetSafeNormal();
		const float EndRoll = FMath::Atan2(
			FVector::DotProduct(FVector::CrossProduct(ProjectedUp, EndUp), EndDir),
			FVector::DotProduct(ProjectedUp, EndUp)
		);
		Piece->SetEndRoll(EndRoll, false);

		FinishComponent(Piece);
		Piece->UpdateMesh();
	}
}

/**
 * @return A new instanced mesh component attached to the track, with no instances yet
 */
UInstancedStaticMeshComponent* ARollercoasterTrack::AddInstancedMesh(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Instances->SetStaticMesh(Mesh);
	if (Material)
	{
		Instances->SetMaterial(0, Material);
	}

	FinishComponent(Instances);
	return Instances;
}

/**
 * Applies the shared settings to a generated component and attaches it to the track.
 */
void ARollercoasterTrack::FinishComponent(UPrimitiveComponent* Component)
{
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(bTrackCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	Component->SetupAttachment(Spline);
	Component->RegisterComponent();
	Generated.Add(Component);
}
