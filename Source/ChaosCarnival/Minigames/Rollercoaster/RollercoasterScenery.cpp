#include "RollercoasterScenery.h"

#include "Minigames/Rollercoaster/RollercoasterTrack.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The forest pack used by the board map.
	const TCHAR* ForestMesh = TEXT("/Game/FAB/Maps/RPGTinyFantasyForest/Mesh/");

	// The engine's flat plane, 100 cm square, used for the water.
	const TCHAR* SceneryPlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");

	// Track points sampled to measure how far something is from it, and to fit the island to it.
	constexpr float TrackSampleSpacing = 200.f;

	// How many random spots to try per thing placed before giving up, when the clearance rules out many spots.
	constexpr int32 TriesPerThing = 8;

	// How far above and below the actor to look for the island's surface.
	constexpr float GroundSearchHeight = 20000.f;

	UStaticMesh* FindForestMesh(const TCHAR* Folder, const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("%s%s/%s.%s"), ForestMesh, Folder, Name, Name);
		ConstructorHelpers::FObjectFinder<UStaticMesh> Finder(*Path);
		return Finder.Succeeded() ? Finder.Object : nullptr;
	}

	FRollercoasterSceneryLayer MakeLayer(UStaticMesh* Mesh, int32 Count, FVector2D Scale, float Clearance, FVector2D Radius, bool bCollision,
		int32 ClusterCount = 0, float ClusterRadius = 0.f)
	{
		FRollercoasterSceneryLayer Layer;
		Layer.Mesh = Mesh;
		Layer.Count = Count;
		Layer.ScaleRange = Scale;
		Layer.TrackClearance = Clearance;
		Layer.RadiusRange = Radius;
		Layer.bCollision = bCollision;
		Layer.ClusterCount = ClusterCount;
		Layer.ClusterRadius = ClusterRadius;
		return Layer;
	}
}

ARollercoasterScenery::ARollercoasterScenery()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	GroundMesh = FindForestMesh(TEXT("LandMass"), TEXT("SM_LM100RND"));

	// The board map's ocean, tinted purple for its night look.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Water(
		TEXT("/Game/FAB/Materials/RPGTinyFantasyForest/MI_Ocean.MI_Ocean"));
	WaterMaterial = Water.Succeeded() ? Water.Object : nullptr;

	// Trees and rocks keep well clear of the track; grass and flowers can grow right up to it.
	// Trees grow in groves with a few loners, grass in patches over a thin even cover, flowers in small clumps.
	UStaticMesh* Tree = FindForestMesh(TEXT("TreePlant"), TEXT("SM_TreeB"));
	UStaticMesh* Grass = FindForestMesh(TEXT("TreePlant"), TEXT("SM_GrassA"));
	UStaticMesh* Flower = FindForestMesh(TEXT("TreePlant"), TEXT("SM_FlowerA"));
	ScatterLayers = {
		MakeLayer(Tree, 70, FVector2D(0.8f, 1.4f), 500.f, FVector2D(0.f, 0.92f), true, 7, 1400.f),
		MakeLayer(Tree, 15, FVector2D(0.8f, 1.3f), 500.f, FVector2D(0.f, 0.92f), true),
		MakeLayer(FindForestMesh(TEXT("BuildingUtilityDeco"), TEXT("SM_TreeStump")), 12, FVector2D(0.8f, 1.2f), 300.f, FVector2D(0.f, 0.9f), true),
		MakeLayer(FindForestMesh(TEXT("Rock"), TEXT("SM_RockA")), 5, FVector2D(0.7f, 1.3f), 400.f, FVector2D(0.6f, 0.95f), true),
		MakeLayer(FindForestMesh(TEXT("Rock"), TEXT("SM_RockF")), 5, FVector2D(0.7f, 1.3f), 400.f, FVector2D(0.6f, 0.95f), true),
		MakeLayer(FindForestMesh(TEXT("Rock"), TEXT("SM_RockG")), 4, FVector2D(0.7f, 1.3f), 400.f, FVector2D(0.6f, 0.95f), true),
		MakeLayer(FindForestMesh(TEXT("Rock"), TEXT("SM_RockL")), 3, FVector2D(0.7f, 1.3f), 400.f, FVector2D(0.6f, 0.95f), true),
		MakeLayer(Grass, 1200, FVector2D(0.8f, 1.6f), 0.f, FVector2D(0.f, 0.97f), false, 35, 800.f),
		MakeLayer(Grass, 400, FVector2D(0.7f, 1.3f), 0.f, FVector2D(0.f, 0.97f), false),
		MakeLayer(Flower, 350, FVector2D(0.8f, 1.3f), 0.f, FVector2D(0.f, 0.95f), false, 40, 350.f),
	};
}

void ARollercoasterScenery::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	Rebuild();
}

void ARollercoasterScenery::BeginPlay()
{
	Super::BeginPlay();

	// The generated parts aren't saved with the level, so build them again in the game.
	Rebuild();
}

/**
 * Builds the island, water and scattered things again, then has the track rebuild its pillars to reach the new ground.
 */
void ARollercoasterScenery::Rebuild()
{
	Clear();

	SampleTrack();
	const float Radius = GetIslandRadius();

	BuildGround(Radius);
	BuildWater(Radius);

	FRandomStream Random(Seed);
	for (const FRollercoasterSceneryLayer& Layer : ScatterLayers)
	{
		BuildLayer(Layer, Radius, Random);
	}

	// The track may have been built before this ground existed, leaving its pillars with nothing to stand on.
	if (Track)
	{
		Track->RebuildTrack();
	}
}

void ARollercoasterScenery::Clear()
{
	for (UPrimitiveComponent* Component : Generated)
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
	}
	Generated.Reset();
	Ground = nullptr;
}

/**
 * @return The island's radius: far enough to cover the whole track plus the margin, or GroundRadius
 */
float ARollercoasterScenery::GetIslandRadius() const
{
	const USplineComponent* Spline = Track ? Track->GetSpline() : nullptr;
	if (!bFitToTrack || !Spline)
	{
		return GroundRadius;
	}

	const FVector Centre = GetActorLocation();
	const float Length = Spline->GetSplineLength();
	float Farthest = 0.f;
	for (float Distance = 0.f; Distance <= Length; Distance += TrackSampleSpacing)
	{
		const FVector Point = Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
		Farthest = FMath::Max(Farthest, FVector::Dist2D(Point, Centre));
	}

	return Farthest + GroundMargin;
}

/**
 * Stretches the island mesh to the radius, with its top at the actor's height.
 */
void ARollercoasterScenery::BuildGround(float Radius)
{
	if (!GroundMesh)
	{
		return;
	}

	const FBox Bounds = GroundMesh->GetBoundingBox();
	const FVector Size = Bounds.GetSize();
	if (Size.X <= KINDA_SMALL_NUMBER || Size.Y <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const FVector Scale(Radius * 2.f / Size.X, Radius * 2.f / Size.Y, GroundHeightScale);

	// Move the mesh so its middle is under the actor and its top is level with it.
	const FVector Centre = Bounds.GetCenter();
	const FVector Offset(-Centre.X * Scale.X, -Centre.Y * Scale.Y, -Bounds.Max.Z * Scale.Z);

	Ground = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Ground->SetStaticMesh(GroundMesh);
	Ground->SetRelativeLocation(Offset);
	Ground->SetRelativeScale3D(Scale);

	// Solid, so players can stand on it and the track's pillars can find it.
	Ground->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	FinishComponent(Ground);
}

/**
 * Lays a large water plane around and under the island.
 */
void ARollercoasterScenery::BuildWater(float Radius)
{
	if (!bWater)
	{
		return;
	}

	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, SceneryPlanePath);
	if (!Plane)
	{
		return;
	}

	const float Width = Radius * 2.f * WaterSize;

	UStaticMeshComponent* Water = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Water->SetStaticMesh(Plane);
	if (WaterMaterial)
	{
		Water->SetMaterial(0, WaterMaterial);
	}
	Water->SetRelativeLocation(FVector(0.f, 0.f, -WaterDepth));
	Water->SetRelativeScale3D(FVector(Width / 100.f, Width / 100.f, 1.f));
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Water->SetCastShadow(false);
	FinishComponent(Water);
}

/**
 * Scatters one kind of thing over the island.
 */
void ARollercoasterScenery::BuildLayer(const FRollercoasterSceneryLayer& Layer, float Radius, FRandomStream& Random)
{
	if (!Layer.Mesh || Layer.Count <= 0)
	{
		return;
	}

	UHierarchicalInstancedStaticMeshComponent* Instances = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Instances->SetStaticMesh(Layer.Mesh);
	if (Layer.bCollision)
	{
		Instances->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
	else
	{
		Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	FinishComponent(Instances);

	const FVector Centre = GetActorLocation();
	const float MinRadius = FMath::Clamp(FMath::Min(Layer.RadiusRange.X, Layer.RadiusRange.Y), 0.f, 1.f) * Radius;
	const float MaxRadius = FMath::Clamp(FMath::Max(Layer.RadiusRange.X, Layer.RadiusRange.Y), 0.f, 1.f) * Radius;

	TArray<FTransform> Transforms;
	Transforms.Reserve(Layer.Count);

	// How far the mesh reaches below its origin, and out to the side from it, at scale 1.
	const FBox MeshBounds = Layer.Mesh->GetBoundingBox();
	const float MeshBottom = MeshBounds.Min.Z;
	const float MeshReach = FMath::Max(
		FVector2D(MeshBounds.Min.X, MeshBounds.Min.Y).GetAbsMax(),
		FVector2D(MeshBounds.Max.X, MeshBounds.Max.Y).GetAbsMax());

	// A random spot spread evenly over the layer's ring of the island.
	// Square root of the distance, or the middle would get crowded.
	auto RandomSpotOnIsland = [&Random, &Centre, MinRadius, MaxRadius]()
	{
		const float Distance = FMath::Sqrt(Random.FRandRange(FMath::Square(MinRadius), FMath::Square(MaxRadius)));
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		return Centre + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
	};

	// Clump middles, if the layer is clumped.
	TArray<FVector> Clusters;
	for (int32 Index = 0; Index < Layer.ClusterCount; ++Index)
	{
		Clusters.Add(RandomSpotOnIsland());
	}

	for (int32 Try = 0; Try < Layer.Count * TriesPerThing && Transforms.Num() < Layer.Count; ++Try)
	{
		FVector Location;
		if (Clusters.IsEmpty())
		{
			Location = RandomSpotOnIsland();
		}
		else
		{
			// Near a random clump's middle: multiplying two random numbers makes most land close to it.
			const FVector& Cluster = Clusters[Random.RandHelper(Clusters.Num())];
			const float Distance = Layer.ClusterRadius * Random.FRand() * Random.FRand();
			const float Angle = Random.FRandRange(0.f, 2.f * PI);
			Location = Cluster + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);

			if (FVector::Dist2D(Location, Centre) > MaxRadius)
			{
				continue;
			}
		}

		// Draw these before any check, so the layout only depends on the Seed, not on which spots were rejected.
		const float Yaw = Random.FRandRange(0.f, 360.f);
		const float Scale = Random.FRandRange(Layer.ScaleRange.X, Layer.ScaleRange.Y);

		// Keep the whole mesh clear of the track, not just its middle: add how far it reaches out sideways.
		if (Layer.TrackClearance > 0.f && GetDistanceToTrack(Location) < Layer.TrackClearance + MeshReach * Scale)
		{
			continue;
		}

		float Height;
		if (!FindGroundHeight(Location, Height))
		{
			continue;
		}

		// Stand the mesh's bottom on the ground. Its origin isn't always at its base (the trees' isn't).
		Location.Z = Height - MeshBottom * Scale;

		Transforms.Add(FTransform(FRotator(0.f, Yaw, 0.f), Location, FVector(Scale)));
	}

	Instances->AddInstances(Transforms, false, true);
}

/**
 * Finds the island's surface under a point.
 */
bool ARollercoasterScenery::FindGroundHeight(const FVector& Location, float& OutHeight) const
{
	const float BaseHeight = GetActorLocation().Z;
	if (!Ground)
	{
		OutHeight = BaseHeight;
		return true;
	}

	const FVector Start(Location.X, Location.Y, BaseHeight + GroundSearchHeight);
	const FVector End(Location.X, Location.Y, BaseHeight - GroundSearchHeight);

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RollercoasterScenery), true);
	if (Ground->LineTraceComponent(Hit, Start, End, Params))
	{
		OutHeight = Hit.ImpactPoint.Z;
		return true;
	}

	// Nothing there: off the edge of the island.
	return false;
}

/**
 * Samples the track seen from above, for GetDistanceToTrack.
 */
void ARollercoasterScenery::SampleTrack()
{
	TrackSamples.Reset();

	const USplineComponent* Spline = Track ? Track->GetSpline() : nullptr;
	if (!Spline)
	{
		return;
	}

	const float Length = Spline->GetSplineLength();
	const int32 Count = FMath::Max(1, FMath::CeilToInt(Length / TrackSampleSpacing));
	for (int32 Index = 0; Index <= Count; ++Index)
	{
		const FVector Point = Spline->GetLocationAtDistanceAlongSpline(Length * Index / Count, ESplineCoordinateSpace::World);
		TrackSamples.Add(FVector2D(Point));
	}
}

/**
 * @return How far the point is from the nearest part of the track seen from above, so a tree under a high part
 *         of the track counts as close to it
 */
float ARollercoasterScenery::GetDistanceToTrack(const FVector& Location) const
{
	if (TrackSamples.Num() < 2)
	{
		return TNumericLimits<float>::Max();
	}

	const FVector2D Point(Location);
	float Closest = TNumericLimits<float>::Max();
	for (int32 Index = 1; Index < TrackSamples.Num(); ++Index)
	{
		const FVector2D& A = TrackSamples[Index - 1];
		const FVector2D& B = TrackSamples[Index];

		// Distance to the straight line between two samples.
		const FVector2D AB = B - A;
		const float LengthSquared = AB.SizeSquared();
		const float T = LengthSquared > 0.f ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / LengthSquared, 0.f, 1.f) : 0.f;
		Closest = FMath::Min(Closest, FVector2D::Distance(Point, A + AB * T));
	}

	return Closest;
}

void ARollercoasterScenery::FinishComponent(UPrimitiveComponent* Component)
{
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetupAttachment(Root);
	Component->RegisterComponent();
	Generated.Add(Component);
}
