#include "RollercoasterTrack.h"

#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// Used when no track mesh is set: the engine cube, squashed into a flat bar.
	const TCHAR* DefaultMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FVector2D DefaultMeshScale(1.5f, 0.2f);

	// Never make more pieces than this, so a tiny segment length can't freeze the editor.
	constexpr int32 MaxPieces = 2000;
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

	RebuildTrackMesh();
}

void ARollercoasterTrack::BeginPlay()
{
	Super::BeginPlay();

	RebuildTrackMesh();
}

void ARollercoasterTrack::RebuildTrackMesh()
{
	for (USplineMeshComponent* Piece : TrackPieces)
	{
		if (Piece)
		{
			Piece->DestroyComponent();
		}
	}
	TrackPieces.Reset();

	UStaticMesh* Mesh = TrackMesh;
	FVector2D MeshScale = TrackMeshScale;
	if (!Mesh)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, DefaultMeshPath);
		MeshScale *= DefaultMeshScale;
	}

	const float TrackLength = GetTrackLength();
	if (!Mesh || TrackLength <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	float PieceLength = SegmentLength;
	if (PieceLength <= 0.f)
	{
		PieceLength = Mesh->GetBoundingBox().GetSize().X;
	}
	PieceLength = FMath::Max(PieceLength, 1.f);

	// Round to a whole number of pieces and stretch them a little so they fill the track exactly.
	const int32 NumPieces = FMath::Clamp(FMath::RoundToInt(TrackLength / PieceLength), 1, MaxPieces);
	const float StretchedLength = TrackLength / NumPieces;

	for (int32 Index = 0; Index < NumPieces; ++Index)
	{
		const float StartDistance = Index * StretchedLength;
		const float EndDistance = StartDistance + StretchedLength;

		const FVector StartPos = Spline->GetLocationAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local);
		const FVector EndPos = Spline->GetLocationAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local);
		const FVector StartTangent = Spline->GetDirectionAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local) * StretchedLength;
		const FVector EndTangent = Spline->GetDirectionAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local) * StretchedLength;
		const FVector StartUp = Spline->GetUpVectorAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local);
		const FVector EndUp = Spline->GetUpVectorAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local);

		USplineMeshComponent* Piece = NewObject<USplineMeshComponent>(this, NAME_None, RF_Transient);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetStaticMesh(Mesh);
		if (TrackMaterial)
		{
			Piece->SetMaterial(0, TrackMaterial);
		}
		Piece->SetCollisionEnabled(bTrackCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		Piece->SetForwardAxis(ESplineMeshAxis::X, false);
		Piece->SetStartScale(MeshScale, false);
		Piece->SetEndScale(MeshScale, false);

		// Orient the piece by the spline's own up direction, so banked turns and loops don't twist.
		// The piece's frame is built from SplineUpDir; the end roll makes up the difference at the far end.
		Piece->SetSplineUpDir(StartUp, false);
		Piece->SetStartAndEnd(StartPos, StartTangent, EndPos, EndTangent, false);
		Piece->SetStartRoll(0.f, false);

		const FVector EndDir = EndTangent.GetSafeNormal();
		const FVector ProjectedUp = FVector::VectorPlaneProject(StartUp, EndDir).GetSafeNormal();
		const float EndRoll = FMath::Atan2(
			FVector::DotProduct(FVector::CrossProduct(ProjectedUp, EndUp), EndDir),
			FVector::DotProduct(ProjectedUp, EndUp)
		);
		Piece->SetEndRoll(EndRoll, false);

		Piece->SetupAttachment(Spline);
		Piece->RegisterComponent();
		Piece->UpdateMesh();

		TrackPieces.Add(Piece);
	}
}
