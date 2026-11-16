#include "CarnivalTent.h"

#include "Minigames/ShrinkingCarousel/CarouselMeshBuilder.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

// Named, not anonymous, so these never clash with another file's helpers when files are compiled together.
namespace CarnivalTentPrivate
{
	const FName TentColorParameter(TEXT("Color"));

	/** The most degrees one flat piece of the round wall covers. Smaller is smoother. */
	constexpr float TentEdgeStepDegrees = 5.f;

	/** The distance from one flag to the next along a string. */
	constexpr float FlagSpacing = 150.f;
	constexpr float FlagWidth = 100.f;
	constexpr float FlagHeight = 120.f;

	/** How far the middle of a string hangs down. */
	constexpr float StrandSag = 300.f;

	/** The engine's sphere is 100 cm wide, so this makes 40 cm bulbs. */
	constexpr float BulbScale = 0.4f;

	/** How many bulbs run along the top of the wall. */
	constexpr int32 RimBulbCount = 96;

	constexpr float BalloonBobHeight = 40.f;
	constexpr float BalloonBobSpeed = 1.3f;
}

namespace TentPrivate = CarnivalTentPrivate;

ACarnivalTent::ACarnivalTent()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Canvas = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Canvas"));
	Canvas->SetupAttachment(Root);
	Canvas->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Canvas->SetCanEverAffectNavigation(false);

	// The flags hang right under the ring light, so they would throw shadows on the carousel.
	Bunting = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Bunting"));
	Bunting->SetupAttachment(Root);
	Bunting->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bunting->SetCanEverAffectNavigation(false);
	Bunting->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicShapeMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")
	);
	Material = BasicShapeMaterial.Object;

	for (int32 ColorIndex = 0; ColorIndex < PartyColorCount; ++ColorIndex)
	{
		UInstancedStaticMeshComponent* Bulbs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(
			FName(*FString::Printf(TEXT("Bulbs%d"), ColorIndex))
		);
		Bulbs->SetupAttachment(Root);
		Bulbs->SetStaticMesh(SphereMesh.Object);
		Bulbs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bulbs->SetCanEverAffectNavigation(false);
		Bulbs->SetCastShadow(false);
		BulbSets.Add(Bulbs);

		UInstancedStaticMeshComponent* Balloons = CreateDefaultSubobject<UInstancedStaticMeshComponent>(
			FName(*FString::Printf(TEXT("Balloons%d"), ColorIndex))
		);
		Balloons->SetupAttachment(Root);
		Balloons->SetStaticMesh(SphereMesh.Object);
		Balloons->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Balloons->SetCanEverAffectNavigation(false);
		BalloonSets.Add(Balloons);
	}

	RingLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("RingLight"));
	RingLight->SetupAttachment(Root);
	RingLight->IntensityUnits = ELightUnits::Unitless;
	RingLight->SetLightColor(FLinearColor(1.f, 0.92f, 0.8f));

	for (int32 LightIndex = 0; LightIndex < MaxSweepLights; ++LightIndex)
	{
		USpotLightComponent* SweepLight = CreateDefaultSubobject<USpotLightComponent>(
			FName(*FString::Printf(TEXT("SweepLight%d"), LightIndex))
		);
		SweepLight->SetupAttachment(Root);
		SweepLight->IntensityUnits = ELightUnits::Unitless;
		SweepLight->SetCastShadows(false);
		SweepLight->SetInnerConeAngle(5.f);
		SweepLight->SetOuterConeAngle(8.f);
		SweepLights.Add(SweepLight);
	}

	PartyColors = {
		FLinearColor(1.f, 0.08f, 0.08f),
		FLinearColor(1.f, 0.75f, 0.03f),
		FLinearColor(0.08f, 0.35f, 1.f),
		FLinearColor(0.12f, 0.85f, 0.2f)
	};
}

void ACarnivalTent::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	BuildTent();
}

void ACarnivalTent::BeginPlay()
{
	Super::BeginPlay();

	BuildTent();
}

/**
 * Sweeps the spotlights around the carousel while they change colour, and bobs the balloons up and down.
 * Only for looks, so every machine uses its own clock.
 */
void ACarnivalTent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Time = GetWorld()->GetTimeSeconds();
	const FTransform& TentTransform = GetActorTransform();

	for (int32 LightIndex = 0; LightIndex < SweepLightCount && LightIndex < SweepLights.Num(); ++LightIndex)
	{
		// Every other light sweeps the other way, and each one drifts in and out, so their paths keep crossing.
		const float Direction = LightIndex % 2 == 0 ? 1.f : -1.f;
		const float TargetAngle = LightIndex * 360.f / SweepLightCount + Direction * SweepSpeed * Time;
		const float TargetRadius = 250.f + 500.f * (0.5f + 0.5f * FMath::Sin(Time * 0.7f + LightIndex));
		const FVector Target = TentTransform.TransformPosition(CarouselMesh::PointAt(TargetRadius, TargetAngle, 0.f));

		USpotLightComponent* SweepLight = SweepLights[LightIndex];
		SweepLight->SetWorldRotation((Target - SweepLight->GetComponentLocation()).Rotation());

		const float Hue = FMath::Fmod(Time * ColorCycleSpeed + static_cast<float>(LightIndex) / SweepLightCount, 1.f);
		SweepLight->SetLightColor(FLinearColor(Hue * 360.f, 1.f, 1.f).HSVToLinearRGB());
	}

	for (int32 SetIndex = 0; SetIndex < BalloonSets.Num() && SetIndex < BalloonRestTransforms.Num(); ++SetIndex)
	{
		const TArray<FTransform>& RestTransforms = BalloonRestTransforms[SetIndex];
		for (int32 BalloonIndex = 0; BalloonIndex < RestTransforms.Num(); ++BalloonIndex)
		{
			FTransform BalloonTransform = RestTransforms[BalloonIndex];
			const float Bob = FMath::Sin(Time * TentPrivate::BalloonBobSpeed + BalloonIndex * 1.7f + SetIndex);
			BalloonTransform.AddToTranslation(FVector(0.0, 0.0, TentPrivate::BalloonBobHeight * Bob));
			BalloonSets[SetIndex]->UpdateInstanceTransform(BalloonIndex, BalloonTransform);
		}

		BalloonSets[SetIndex]->MarkRenderStateDirty();
	}
}

/**
 * Builds everything: canvas, flags, bulbs, balloons and lights.
 */
void ACarnivalTent::BuildTent()
{
	Materials.Reset();

	while (PartyColors.Num() < PartyColorCount)
	{
		PartyColors.Add(FLinearColor::White);
	}

	BuildCanvas();
	BuildStrands();
	BuildBalloons();
	BuildLights();
}

/**
 * Builds the striped wall and the cone-shaped roof, facing inwards so they are seen from inside the tent,
 * and a dark floor at the bottom of the pit, so the tent is closed all round.
 */
void ACarnivalTent::BuildCanvas()
{
	CarouselMesh::FMeshBuilder Stripes[2];
	CarouselMesh::FMeshBuilder PitFloor;

	const float StripeAngle = 360.f / StripeCount;
	const int32 StepsPerStripe = FMath::Max(1, FMath::CeilToInt(StripeAngle / TentPrivate::TentEdgeStepDegrees));
	const float StepAngle = StripeAngle / StepsPerStripe;
	const float RoofRise = RoofTop - WallTop;
	const FVector Peak(0.0, 0.0, RoofTop);

	// The roof's normal pointing into the tent: down, and in towards the middle.
	auto RoofNormal = [this, RoofRise](float Angle)
	{
		return CarouselMesh::PointAt(-RoofRise, Angle, -Radius).GetSafeNormal();
	};

	for (int32 Stripe = 0; Stripe < StripeCount; ++Stripe)
	{
		CarouselMesh::FMeshBuilder& Mesh = Stripes[Stripe % 2];

		for (int32 Step = 0; Step < StepsPerStripe; ++Step)
		{
			const float Angle0 = Stripe * StripeAngle + Step * StepAngle;
			const float Angle1 = Angle0 + StepAngle;

			Mesh.AddCurvedEdge(Radius, Angle0, Angle1, WallTop, WallBottom, -1.f);

			const int32 V0 = Mesh.AddVertex(CarouselMesh::PointAt(Radius, Angle0, WallTop), RoofNormal(Angle0));
			const int32 V1 = Mesh.AddVertex(CarouselMesh::PointAt(Radius, Angle1, WallTop), RoofNormal(Angle1));
			const int32 V2 = Mesh.AddVertex(Peak, FVector::DownVector);
			Mesh.AddTriangle(V0, V1, V2, RoofNormal((Angle0 + Angle1) * 0.5f));

			PitFloor.AddFlatTriangle(
				FVector(0.0, 0.0, WallBottom),
				CarouselMesh::PointAt(Radius, Angle0, WallBottom),
				CarouselMesh::PointAt(Radius, Angle1, WallBottom),
				FVector::UpVector
			);
		}
	}

	Canvas->ClearAllMeshSections();

	for (int32 Section = 0; Section < 2; ++Section)
	{
		Stripes[Section].CreateSection(Canvas, Section);
		Canvas->SetMaterial(Section, MakeColoredMaterial(Material, Section == 0 ? StripeColorA : StripeColorB));
	}

	PitFloor.CreateSection(Canvas, 2);
	Canvas->SetMaterial(2, MakeColoredMaterial(Material, PitColor));
}

/**
 * Hangs strings of flags and bulbs from the top of the roof to the wall, and a row of bulbs along the top of the wall.
 */
void ACarnivalTent::BuildStrands()
{
	CarouselMesh::FMeshBuilder Flags[PartyColorCount];

	for (UInstancedStaticMeshComponent* Bulbs : BulbSets)
	{
		Bulbs->ClearInstances();
	}

	const FVector BulbSize(TentPrivate::BulbScale);
	int32 FlagNumber = 0;
	int32 BulbNumber = 0;

	for (int32 Strand = 0; Strand < StrandCount; ++Strand)
	{
		// A little longer than the straight line, because the string sags.
		const float Length = FVector::Dist(GetStrandPoint(Strand, 0.f), GetStrandPoint(Strand, 1.f)) * 1.1f;
		const int32 FlagCount = FMath::Max(1, FMath::FloorToInt(Length / TentPrivate::FlagSpacing));
		const float FlagAlpha = TentPrivate::FlagWidth / Length;
		const float SpacingAlpha = 1.f / FlagCount;

		for (int32 FlagIndex = 0; FlagIndex < FlagCount; ++FlagIndex)
		{
			const float Start = FlagIndex * SpacingAlpha;
			const FVector Left = GetStrandPoint(Strand, Start);
			const FVector Right = GetStrandPoint(Strand, FMath::Min(Start + FlagAlpha, 1.f));
			const FVector Tip = (Left + Right) * 0.5 - FVector(0.0, 0.0, TentPrivate::FlagHeight);
			Flags[FlagNumber++ % PartyColorCount].AddTwoSidedTriangle(Left, Right, Tip);

			// A bulb in the gap before the next flag
			const float BulbAlpha = FMath::Min(Start + (FlagAlpha + SpacingAlpha) * 0.5f, 1.f);
			const FVector BulbSpot = GetStrandPoint(Strand, BulbAlpha) - FVector(0.0, 0.0, 15.0);
			BulbSets[BulbNumber++ % PartyColorCount]->AddInstance(FTransform(FRotator::ZeroRotator, BulbSpot, BulbSize));
		}
	}

	for (int32 RimIndex = 0; RimIndex < TentPrivate::RimBulbCount; ++RimIndex)
	{
		const float Angle = RimIndex * 360.f / TentPrivate::RimBulbCount;
		const FVector BulbSpot = CarouselMesh::PointAt(Radius - 40.f, Angle, WallTop - 60.f);
		BulbSets[RimIndex % PartyColorCount]->AddInstance(FTransform(FRotator::ZeroRotator, BulbSpot, BulbSize));
	}

	Bunting->ClearAllMeshSections();

	for (int32 ColorIndex = 0; ColorIndex < PartyColorCount; ++ColorIndex)
	{
		Flags[ColorIndex].CreateSection(Bunting, ColorIndex);
		Bunting->SetMaterial(ColorIndex, MakeColoredMaterial(Material, PartyColors[ColorIndex]));

		UMaterialInterface* GlowMaterial = BulbMaterial ? BulbMaterial.Get() : Material.Get();
		BulbSets[ColorIndex]->SetMaterial(0, MakeColoredMaterial(GlowMaterial, PartyColors[ColorIndex]));
	}
}

/**
 * Scatters balloons along the wall. The same every time, so the tent does not change when it is rebuilt.
 */
void ACarnivalTent::BuildBalloons()
{
	BalloonRestTransforms.SetNum(PartyColorCount);

	for (int32 ColorIndex = 0; ColorIndex < PartyColorCount; ++ColorIndex)
	{
		BalloonSets[ColorIndex]->ClearInstances();
		BalloonRestTransforms[ColorIndex].Reset();
	}

	FRandomStream Random(1234);
	const FVector BalloonSize(1.6, 1.6, 2.0);

	for (int32 BalloonIndex = 0; BalloonIndex < BalloonCount; ++BalloonIndex)
	{
		const float Angle = BalloonIndex * 360.f / BalloonCount + Random.FRandRange(-4.f, 4.f);
		const float Height = Random.FRandRange(200.f, FMath::Max(300.f, WallTop - 500.f));
		const FTransform BalloonTransform(FRotator::ZeroRotator, CarouselMesh::PointAt(Radius - 160.f, Angle, Height), BalloonSize);

		const int32 ColorIndex = BalloonIndex % PartyColorCount;
		BalloonSets[ColorIndex]->AddInstance(BalloonTransform);
		BalloonRestTransforms[ColorIndex].Add(BalloonTransform);
	}

	for (int32 ColorIndex = 0; ColorIndex < PartyColorCount; ++ColorIndex)
	{
		BalloonSets[ColorIndex]->SetMaterial(0, MakeColoredMaterial(Material, PartyColors[ColorIndex]));
	}
}

/**
 * Hangs the ring light at the top of the tent, pointing down, and the sweeping spotlights around it.
 */
void ACarnivalTent::BuildLights()
{
	const float LightReach = RoofTop - WallBottom;

	RingLight->SetRelativeLocation(FVector(0.0, 0.0, RoofTop - 400.f));
	RingLight->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
	RingLight->SetIntensity(RingLightIntensity);
	RingLight->SetOuterConeAngle(RingLightAngle);
	RingLight->SetInnerConeAngle(RingLightAngle * 0.7f);
	RingLight->SetAttenuationRadius(LightReach);

	const float RoofRise = RoofTop - WallTop;
	const float LightRadius = Radius * 0.45f;

	// Just under the roof, which is lower further out.
	const float LightHeight = RoofTop - RoofRise * (LightRadius / Radius) - 150.f;

	for (int32 LightIndex = 0; LightIndex < SweepLights.Num(); ++LightIndex)
	{
		USpotLightComponent* SweepLight = SweepLights[LightIndex];
		const bool bUsed = LightIndex < SweepLightCount;
		SweepLight->SetVisibility(bUsed);

		if (!bUsed)
		{
			continue;
		}

		const float Angle = LightIndex * 360.f / SweepLightCount;
		SweepLight->SetRelativeLocation(CarouselMesh::PointAt(LightRadius, Angle, LightHeight));
		SweepLight->SetRelativeRotation(FRotator(-70.0, Angle + 180.0, 0.0));
		SweepLight->SetIntensity(SweepLightIntensity);
		SweepLight->SetAttenuationRadius(LightReach);
	}
}

FVector ACarnivalTent::GetStrandPoint(int32 StrandIndex, float Alpha) const
{
	const float Angle = (StrandIndex + 0.5f) * 360.f / FMath::Max(1, StrandCount);
	const FVector Top = CarouselMesh::PointAt(120.f, Angle, RoofTop - 250.f);
	const FVector Bottom = CarouselMesh::PointAt(Radius - 80.f, Angle, WallTop - 120.f);

	return FMath::Lerp(Top, Bottom, Alpha) - FVector(0.0, 0.0, TentPrivate::StrandSag * FMath::Sin(PI * Alpha));
}

UMaterialInstanceDynamic* ACarnivalTent::MakeColoredMaterial(UMaterialInterface* BaseMaterial, const FLinearColor& Color)
{
	if (!BaseMaterial)
	{
		return nullptr;
	}

	UMaterialInstanceDynamic* ColoredMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	ColoredMaterial->SetVectorParameterValue(TentPrivate::TentColorParameter, Color);
	Materials.Add(ColoredMaterial);

	return ColoredMaterial;
}
