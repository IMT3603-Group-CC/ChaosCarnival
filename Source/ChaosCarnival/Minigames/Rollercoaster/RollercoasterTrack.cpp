#include "RollercoasterTrack.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The board map's carnival materials (from the haunted carousel), so the ride matches its night carnival look.
	const TCHAR* CarnivalMaterials = TEXT("/Game/ChaosCarnavial/SM_HauntedCarousel/Materials/");

	// Engine basic shapes, used when no custom mesh is set. Both are 100 cm and centred.
	// The cylinder's length runs along Z.
	const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* BasicMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const FName CarouselColorParameter(TEXT("Color"));
	constexpr float BasicShapeSize = 100.f;

	// Never make more of any one thing than this, so a tiny spacing can't freeze the editor.
	constexpr int32 MaxCount = 4000;

	// No pillars where the track leans more than this, e.g. upside down in a loop.
	constexpr float MinUpForPillar = 0.3f;

	UMaterialInterface* FindCarnivalMaterial(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("%s%s.%s"), CarnivalMaterials, Name, Name);
		ConstructorHelpers::FObjectFinder<UMaterialInterface> Finder(*Path);
		return Finder.Succeeded() ? Finder.Object : nullptr;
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

	// Gold rails like the carousel's trim, iron ties, and purple pillars to sit in the purple night.
	// If a material is missing, the matching colour is used instead.
	RailMaterial = FindCarnivalMaterial(TEXT("Tarnished_Gold"));
	TieMaterial = FindCarnivalMaterial(TEXT("Blackened_Iron"));
	PillarMaterial = FindCarnivalMaterial(TEXT("Midnight_Purple"));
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
	UStaticMesh* Mesh = RailMesh;
	ESplineMeshAxis::Type Axis = ESplineMeshAxis::X;
	FVector2D CrossScale(1.f, 1.f);

	if (!Mesh)
	{
		// The cylinder is 100 cm across and runs along Z, so bend it along Z and shrink it to the rail's thickness.
		Mesh = LoadObject<UStaticMesh>(nullptr, CylinderPath);
		Axis = ESplineMeshAxis::Z;
		CrossScale = FVector2D(RailRadius * 2.f / BasicShapeSize);
	}

	UMaterialInterface* Material = GetMaterial(RailMaterial, RailColor);
	const float HalfGauge = RailGauge * 0.5f;

	AddBentMesh(Mesh, Material, Axis, CrossScale, -HalfGauge, RailSegmentLength);
	AddBentMesh(Mesh, Material, Axis, CrossScale, HalfGauge, RailSegmentLength);
}

void ARollercoasterTrack::BuildExtraMesh()
{
	if (!TrackMesh)
	{
		return;
	}

	const float PieceLength = FMath::Max(TrackMesh->GetBoundingBox().GetSize().X, 10.f);
	AddBentMesh(TrackMesh, TrackMaterial, ESplineMeshAxis::X, TrackMeshScale, 0.f, PieceLength);
}

void ARollercoasterTrack::BuildTies()
{
	if (TieSpacing <= 0.f)
	{
		return;
	}

	UStaticMesh* Mesh = TieMesh ? TieMesh.Get() : LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!Mesh)
	{
		return;
	}

	UInstancedStaticMeshComponent* Ties = AddInstancedMesh(Mesh, GetMaterial(TieMaterial, TieColor));

	// Scale a 100 cm box to the tie size, or use a custom mesh as it is.
	const FVector Scale = TieMesh ? FVector::OneVector : TieSize / BasicShapeSize;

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
		const FVector Location = OnTrack.GetLocation() - OnTrack.GetRotation().GetUpVector() * Drop;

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

	UStaticMesh* Mesh = PillarMesh ? PillarMesh.Get() : LoadObject<UStaticMesh>(nullptr, CylinderPath);
	if (!Mesh)
	{
		return;
	}

	UInstancedStaticMeshComponent* Pillars = AddInstancedMesh(Mesh, GetMaterial(PillarMaterial, PillarColor));

	const float Thickness = PillarRadius * 2.f / BasicShapeSize;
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

		// The mesh is 100 cm tall and centred, so stretch it to the height and put it halfway down.
		const FVector Middle(Top.X, Top.Y, Hit.ImpactPoint.Z + Height * 0.5f);
		const FVector Scale(Thickness, Thickness, Height / BasicShapeSize);

		Pillars->AddInstance(FTransform(FQuat::Identity, Middle, Scale), true);
	}
}

/**
 * Lays one mesh along the spline as a chain of bent pieces.
 */
void ARollercoasterTrack::AddBentMesh(UStaticMesh* Mesh, UMaterialInterface* Material, uint8 ForwardAxis, const FVector2D& CrossScale, float SideOffset, float PieceLength)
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
 * @return The custom material if set, otherwise the engine's basic shape material in the given colour
 */
UMaterialInterface* ARollercoasterTrack::GetMaterial(UMaterialInterface* Custom, const FLinearColor& Color)
{
	if (Custom)
	{
		return Custom;
	}

	UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, BasicMaterialPath);
	if (!Basic)
	{
		return nullptr;
	}

	UMaterialInstanceDynamic* Coloured = UMaterialInstanceDynamic::Create(Basic, this);
	Coloured->SetFlags(RF_Transient);
	Coloured->SetVectorParameterValue(CarouselColorParameter, Color);
	return Coloured;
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
