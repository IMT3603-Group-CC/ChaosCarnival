#include "DuckShootingBooth.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "Math/RotationMatrix.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "DuckShootingBooth"

/**
 * The booth's groups of shapes. Every shape in a group has the same mesh and color.
 */
enum class EBoothPart : uint8
{
	// Cubes
	Red,
	Bone,
	Gold,
	Purple,
	Night,

	// Cylinders
	Curtain,

	// Spheres
	Face,
	Nose,
	Fog,
	Cloud,

	// Cones
	PurpleCone,
	RedCone,
	GoldCone,

	// Shapes that shine in the dark
	BulbsA,
	BulbsB,
	Eyes,
	Moon,
	WheelLights,
	WheelSpokes,

	Count
};

namespace
{
	enum class EBoothMesh : uint8
	{
		Cube,
		Sphere,
		Cylinder,
		Cone
	};

	/** How a group of shapes is lit. */
	enum class EBoothLook : uint8
	{
		// Lit only by the booth's colored lights, never by the board's sun
		Matte,
		// The tent around the booth, which shades everything inside from the board's sun
		Tent,
		// Lit only by the glow light, so it looks like it shines in the dark
		Glow
	};

	struct FBoothPartInfo
	{
		const TCHAR* Name;
		EBoothMesh Mesh;
		EBoothLook Look;
		FLinearColor Color;
	};

	// In the same order as EBoothPart.
	const FBoothPartInfo PartInfos[] = {
		{TEXT("RedShapes"), EBoothMesh::Cube, EBoothLook::Matte, FLinearColor(0.5f, 0.03f, 0.04f)},
		{TEXT("BoneShapes"), EBoothMesh::Cube, EBoothLook::Matte, FLinearColor(0.78f, 0.7f, 0.55f)},
		{TEXT("GoldShapes"), EBoothMesh::Cube, EBoothLook::Matte, FLinearColor(0.9f, 0.55f, 0.05f)},
		{TEXT("PurpleShapes"), EBoothMesh::Cube, EBoothLook::Matte, FLinearColor(0.16f, 0.03f, 0.3f)},
		{TEXT("NightShapes"), EBoothMesh::Cube, EBoothLook::Tent, FLinearColor(0.02f, 0.005f, 0.05f)},
		{TEXT("CurtainShapes"), EBoothMesh::Cylinder, EBoothLook::Matte, FLinearColor(0.28f, 0.03f, 0.4f)},
		{TEXT("FaceShapes"), EBoothMesh::Sphere, EBoothLook::Matte, FLinearColor(0.85f, 0.82f, 0.75f)},
		{TEXT("NoseShapes"), EBoothMesh::Sphere, EBoothLook::Matte, FLinearColor(0.7f, 0.02f, 0.02f)},
		{TEXT("FogShapes"), EBoothMesh::Sphere, EBoothLook::Matte, FLinearColor(0.3f, 0.1f, 0.45f)},
		{TEXT("CloudShapes"), EBoothMesh::Sphere, EBoothLook::Matte, FLinearColor(0.1f, 0.05f, 0.18f)},
		{TEXT("PurpleCones"), EBoothMesh::Cone, EBoothLook::Matte, FLinearColor(0.3f, 0.05f, 0.5f)},
		{TEXT("RedCones"), EBoothMesh::Cone, EBoothLook::Matte, FLinearColor(0.6f, 0.04f, 0.05f)},
		{TEXT("GoldCones"), EBoothMesh::Cone, EBoothLook::Matte, FLinearColor(0.95f, 0.5f, 0.05f)},
		{TEXT("BulbsA"), EBoothMesh::Sphere, EBoothLook::Glow, FLinearColor(1.f, 0.6f, 0.15f)},
		{TEXT("BulbsB"), EBoothMesh::Sphere, EBoothLook::Glow, FLinearColor(1.f, 0.6f, 0.15f)},
		{TEXT("EyeShapes"), EBoothMesh::Sphere, EBoothLook::Glow, FLinearColor(1.f, 0.75f, 0.1f)},
		{TEXT("MoonShapes"), EBoothMesh::Sphere, EBoothLook::Glow, FLinearColor(0.9f, 0.85f, 0.65f)},
		{TEXT("WheelLights"), EBoothMesh::Sphere, EBoothLook::Glow, FLinearColor(1.f, 0.1f, 0.7f)},
		{TEXT("WheelSpokes"), EBoothMesh::Cube, EBoothLook::Glow, FLinearColor(0.1f, 0.012f, 0.08f)},
	};

	static_assert(
		UE_ARRAY_COUNT(PartInfos) == static_cast<int32>(EBoothPart::Count),
		"PartInfos needs one entry for each EBoothPart."
	);

	// A bulb that is off, and the jester's eyes while they are shut.
	const FLinearColor DarkBulbColor(0.03f, 0.012f, 0.002f);
	const FLinearColor ShutEyeColor(0.02f, 0.005f, 0.f);

	// Engine basic shapes are 100 units across.
	constexpr float ShapeSize = 100.f;

	// The booth is laid out around the players, who stand at X = 0 and look along +X.
	// The ducks move at X = 1000, up to 425 to each side, at heights 150 and 300.
	constexpr float CounterX = 300.f;
	constexpr float FrameX = 800.f;
	constexpr float MistX = 950.f;
	constexpr float FogX = 1150.f;

	// The moon, the jester and the Ferris wheel, just in front of the tent's far wall.
	constexpr float SkyX = 1340.f;

	// The dark tent around everything, from behind the players to behind the ducks.
	constexpr float TentNearX = -300.f;
	constexpr float TentFarX = 1400.f;
	constexpr float TentHalfWidth = 1300.f;
	constexpr float TentHeight = 1000.f;
	constexpr float TentThickness = 60.f;

	// The opening the ducks are seen through, wider than the ducks' path.
	constexpr float OpeningHalfWidth = 560.f;
	constexpr float OpeningTop = 450.f;

	constexpr float FrameDepth = 60.f;
	constexpr float PostWidth = 100.f;
	constexpr float PostTop = 500.f;
	constexpr float StripeHeight = 50.f;
	constexpr float BulbSpacing = 70.f;

	// The sign hangs crooked above the opening.
	constexpr float SignHeight = 150.f;
	constexpr float SignHalfWidth = OpeningHalfWidth + PostWidth;
	constexpr float SignTilt = 3.f;

	// The jester's face. Players see the night sky between heights 385 and 600: the ducks cover what is below, the sign what is above.
	constexpr float FaceZ = 480.f;

	constexpr float WheelRadius = 100.f;
	const FVector WheelCenter(SkyX + 5.f, 430.f, 495.f);

	// How often the jester shuts its eyes, as a chance for each blink of the bulbs.
	constexpr float ShutEyesChance = 0.1f;

	struct FBoothLight
	{
		FVector Location;
		FLinearColor Color;

		// How bright the light is compared to the booth's LightIntensity.
		float Strength;
	};

	const FBoothLight BoothLights[] = {
		// Warm light on the sign and the ducks.
		{FVector(450.f, 0.f, 420.f), FLinearColor(1.f, 0.72f, 0.4f), 1.f},
		// Purple light from the players' side, on the counter.
		{FVector(-100.f, 0.f, 320.f), FLinearColor(0.55f, 0.3f, 1.f), 1.f},
		// Pink and violet at the sides.
		{FVector(700.f, -700.f, 300.f), FLinearColor(1.f, 0.2f, 0.6f), 0.8f},
		{FVector(700.f, 700.f, 300.f), FLinearColor(0.5f, 0.25f, 1.f), 0.8f},
		// Red from below on the jester and the mist.
		{FVector(1260.f, 0.f, 200.f), FLinearColor(1.f, 0.15f, 0.3f), 0.35f},
	};

	// Far behind the players, so everything that shines is lit from the front and about equally bright.
	const FVector GlowLightLocation(-1500.f, 0.f, 400.f);
}

ADuckShootingBooth::ADuckShootingBooth()
{
	// Only turns the Ferris wheel.
	PrimaryActorTick.bCanEverTick = true;

	Title = LOCTEXT("Title", "DUCK SHOOTING");
	Subtitle = LOCTEXT("Subtitle", "CHAOS CARNIVAL");

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	WheelPivot = CreateDefaultSubobject<USceneComponent>(TEXT("WheelPivot"));
	WheelPivot->SetupAttachment(Root);
	WheelPivot->SetRelativeLocation(WheelCenter);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicShapeMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")
	);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> UnlitTextMaterial(
		TEXT("/Engine/EngineMaterials/UnlitText.UnlitText")
	);
	ShapeMaterial = BasicShapeMaterial.Object;

	// In the same order as EBoothMesh.
	UStaticMesh* Meshes[] = {Cube.Object, Sphere.Object, Cylinder.Object, Cone.Object};

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PartInfos); Index++)
	{
		const FBoothPartInfo& Info = PartInfos[Index];
		const EBoothPart Part = static_cast<EBoothPart>(Index);
		const bool bOnWheel = Part == EBoothPart::WheelLights || Part == EBoothPart::WheelSpokes;

		// The shapes are only decoration, so shots go through them.
		UInstancedStaticMeshComponent* Group = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Info.Name);
		Group->SetupAttachment(bOnWheel ? WheelPivot : Root);
		Group->SetStaticMesh(Meshes[static_cast<int32>(Info.Mesh)]);
		Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Group->SetCanEverAffectNavigation(false);

		// Lighting channels decide which lights reach a shape. The board's sun is on channel 0,
		// the booth's colored lights on channels 0 and 1, and the glow light on channel 2.
		if (Info.Look != EBoothLook::Tent)
		{
			Group->SetCastShadow(false);
			Group->LightingChannels.bChannel0 = false;
			Group->LightingChannels.bChannel1 = Info.Look == EBoothLook::Matte;
			Group->LightingChannels.bChannel2 = Info.Look == EBoothLook::Glow;
		}

		Shapes.Add(Group);
	}

	// The text shines by itself, so it can be read in the dark. Where it sits on the sign is set in BuildFrame.
	TitleText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("TitleText"));
	TitleText->SetupAttachment(Root);
	TitleText->SetHorizontalAlignment(EHTA_Center);
	TitleText->SetVerticalAlignment(EVRTA_TextCenter);
	TitleText->SetWorldSize(52.f);
	TitleText->SetTextRenderColor(FColor(255, 190, 60));
	TitleText->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SubtitleText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("SubtitleText"));
	SubtitleText->SetupAttachment(Root);
	SubtitleText->SetHorizontalAlignment(EHTA_Center);
	SubtitleText->SetVerticalAlignment(EVRTA_TextCenter);
	SubtitleText->SetWorldSize(26.f);
	SubtitleText->SetTextRenderColor(FColor(235, 225, 200));
	SubtitleText->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (UnlitTextMaterial.Succeeded())
	{
		TitleText->SetTextMaterial(UnlitTextMaterial.Object);
		SubtitleText->SetTextMaterial(UnlitTextMaterial.Object);
	}

	// The colored lights also light the ducks, which are on channel 0 like everything else in the game.
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(BoothLights); Index++)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("Light%d"), Index));
		Light->SetupAttachment(Root);
		Light->SetRelativeLocation(BoothLights[Index].Location);
		Light->LightingChannels.bChannel1 = true;
		Lights.Add(Light);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(Root);
	GlowLight->SetRelativeLocation(GlowLightLocation);
	GlowLight->LightingChannels.bChannel0 = false;
	GlowLight->LightingChannels.bChannel2 = true;
}

/**
 * Turns the Ferris wheel.
 */
void ADuckShootingBooth::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	WheelPivot->AddLocalRotation(FRotator(0.f, 0.f, WheelSpeed * DeltaSeconds));
}

void ADuckShootingBooth::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildBooth();
}

/**
 * Builds the booth again for the game, so it never depends on what the editor saved, and starts the bulbs blinking.
 */
void ADuckShootingBooth::BeginPlay()
{
	Super::BeginPlay();

	BuildBooth();
	GetWorldTimerManager().SetTimer(BlinkTimer, this, &ADuckShootingBooth::BlinkBulbs, BlinkInterval, true);
}

void ADuckShootingBooth::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(BlinkTimer);
	Super::EndPlay(EndPlayReason);
}

/**
 * Places every shape and sets the colors, sign and lights.
 */
void ADuckShootingBooth::BuildBooth()
{
	for (UInstancedStaticMeshComponent* Group : Shapes)
	{
		if (Group)
		{
			Group->ClearInstances();
		}
	}

	BuildTent();
	BuildCounter();
	BuildFrame();
	BuildCurtains();
	BuildScenery();
	BuildJester();
	BuildWheel();

	static const FName ColorParameter(TEXT("Color"));

	ShapeMaterials.Reset();
	for (int32 Index = 0; Index < Shapes.Num() && Index < UE_ARRAY_COUNT(PartInfos); Index++)
	{
		UMaterialInstanceDynamic* Material = ShapeMaterial && Shapes[Index]
			? Shapes[Index]->CreateDynamicMaterialInstance(0, ShapeMaterial)
			: nullptr;
		if (Material)
		{
			Material->SetVectorParameterValue(ColorParameter, PartInfos[Index].Color);
		}

		ShapeMaterials.Add(Material);
	}

	// Half of the bulbs start dark. BlinkBulbs swaps the two halves.
	bBulbsSwapped = false;
	SetColor(EBoothPart::BulbsB, DarkBulbColor);

	TitleText->SetText(Title);
	SubtitleText->SetText(Subtitle);

	for (int32 Index = 0; Index < Lights.Num() && Index < UE_ARRAY_COUNT(BoothLights); Index++)
	{
		UPointLightComponent* Light = Lights[Index];
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(LightIntensity * BoothLights[Index].Strength);
		Light->SetLightColor(BoothLights[Index].Color);
		Light->SetAttenuationRadius(1500.f);
		Light->SetCastShadows(false);
	}

	GlowLight->SetIntensityUnits(ELightUnits::Candelas);
	GlowLight->SetIntensity(GlowIntensity);
	GlowLight->SetLightColor(FLinearColor::White);
	GlowLight->SetAttenuationRadius(5000.f);
	GlowLight->SetCastShadows(false);
}

/**
 * A dark tent around the booth and the players. It keeps the board's sunlight out, so the booth is only lit
 * by its own lights. The far wall and the side walls are the night sky, with stars.
 */
void ADuckShootingBooth::BuildTent()
{
	const float Length = TentFarX - TentNearX;
	const float MiddleX = (TentNearX + TentFarX) / 2.f;
	const float Width = TentHalfWidth * 2.f + TentThickness;

	// Floor and roof.
	Add(EBoothPart::Night, FVector(MiddleX, 0.f, 1.f), FVector(Length, Width, 2.f));
	Add(EBoothPart::Night, FVector(MiddleX, 0.f, TentHeight), FVector(Length + TentThickness, Width, TentThickness));

	// The wall behind the players and the far wall behind the ducks.
	for (const float X : {TentNearX, TentFarX})
	{
		Add(EBoothPart::Night, FVector(X, 0.f, TentHeight / 2.f), FVector(TentThickness, Width, TentHeight));
	}

	for (const float Side : {-1.f, 1.f})
	{
		Add(EBoothPart::Night, FVector(MiddleX, Side * TentHalfWidth, TentHeight / 2.f), FVector(Length, TentThickness, TentHeight));
	}

	// Stars on the far wall and the side walls. The same seed every time, so every player sees the same sky.
	FRandomStream Random(1313);
	const float StarInset = TentThickness / 2.f + 8.f;

	for (int32 Index = 0; Index < 50; Index++)
	{
		const float Y = Random.FRandRange(-TentHalfWidth + 60.f, TentHalfWidth - 60.f);
		const float Z = Random.FRandRange(400.f, TentHeight - 60.f);
		const float Size = Random.FRandRange(6.f, 14.f);
		Add(EBoothPart::Moon, FVector(TentFarX - StarInset, Y, Z), FVector(Size));
	}

	for (const float Side : {-1.f, 1.f})
	{
		for (int32 Index = 0; Index < 20; Index++)
		{
			const float X = Random.FRandRange(FrameX, TentFarX - 60.f);
			const float Z = Random.FRandRange(300.f, TentHeight - 60.f);
			const float Size = Random.FRandRange(6.f, 14.f);
			Add(EBoothPart::Moon, FVector(X, Side * (TentHalfWidth - StarInset), Z), FVector(Size));
		}
	}
}

/**
 * A counter with purple and bone stripes in front of the players, with a gold top.
 */
void ADuckShootingBooth::BuildCounter()
{
	constexpr int32 Stripes = 12;
	constexpr float StripeWidth = 100.f;
	constexpr float Height = 100.f;
	constexpr float Depth = 60.f;

	for (int32 Index = 0; Index < Stripes; Index++)
	{
		const float Y = (Index - Stripes / 2 + 0.5f) * StripeWidth;
		Add(
			Index % 2 == 0 ? EBoothPart::Purple : EBoothPart::Bone,
			FVector(CounterX, Y, Height / 2.f),
			FVector(Depth, StripeWidth, Height)
		);
	}

	Add(EBoothPart::Gold, FVector(CounterX, 0.f, Height + 5.f), FVector(Depth + 20.f, Stripes * StripeWidth + 20.f, 10.f));
}

/**
 * Striped posts on both sides of the opening, and the crooked sign above it with its text, bulbs and flags.
 */
void ADuckShootingBooth::BuildFrame()
{
	// Posts in red and bone stripes, from the floor to behind the sign.
	const float PostY = OpeningHalfWidth + PostWidth / 2.f;
	const int32 PostStripes = FMath::RoundToInt32(PostTop / StripeHeight);
	for (const float Side : {-1.f, 1.f})
	{
		for (int32 Index = 0; Index < PostStripes; Index++)
		{
			Add(
				Index % 2 == 0 ? EBoothPart::Red : EBoothPart::Bone,
				FVector(FrameX, Side * PostY, (Index + 0.5f) * StripeHeight),
				FVector(FrameDepth, PostWidth, StripeHeight)
			);
		}
	}

	// Everything on the sign is placed from the sign's middle and tilts with it.
	const FTransform Sign(FRotator(0.f, 0.f, SignTilt), FVector(FrameX, 0.f, OpeningTop + SignHeight / 2.f));
	auto AddOnSign = [this, &Sign](EBoothPart Part, const FVector& Center, const FVector& Size, const FQuat& Rotation = FQuat::Identity)
	{
		Add(Part, Sign.TransformPosition(Center), Size, Sign.GetRotation() * Rotation);
	};

	// The sign, a little thicker than the posts so it covers their tops, with gold trim along its top and bottom.
	AddOnSign(EBoothPart::Purple, FVector::ZeroVector, FVector(FrameDepth + 4.f, SignHalfWidth * 2.f, SignHeight));
	for (const float Side : {-1.f, 1.f})
	{
		AddOnSign(EBoothPart::Gold, FVector(0.f, 0.f, Side * SignHeight / 2.f), FVector(FrameDepth + 10.f, SignHalfWidth * 2.f + 10.f, 12.f));
	}

	// Text faces +X, so it is turned around to face the players.
	const float TextX = -(FrameDepth / 2.f + 6.f);
	const FRotator FacePlayers(0.f, 180.f, 0.f);
	TitleText->SetRelativeTransform(FTransform(FacePlayers, FVector(TextX, 0.f, -22.f)) * Sign);
	SubtitleText->SetRelativeTransform(FTransform(FacePlayers, FVector(TextX, 0.f, 38.f)) * Sign);

	// Bulbs just in front of the frame. Every other bulb is in the other blinking half.
	const float BulbX = -(FrameDepth / 2.f + 8.f);
	const FVector BulbSize(16.f, 24.f, 24.f);
	int32 BulbIndex = 0;
	auto NextBulbs = [&BulbIndex]()
	{
		return BulbIndex++ % 2 == 0 ? EBoothPart::BulbsA : EBoothPart::BulbsB;
	};

	// Along the top and bottom of the sign.
	const float RowHalfWidth = SignHalfWidth - 20.f;
	const int32 RowBulbs = FMath::FloorToInt32(RowHalfWidth * 2.f / BulbSpacing);
	for (const float Side : {-1.f, 1.f})
	{
		for (int32 Index = 0; Index <= RowBulbs; Index++)
		{
			const float Y = -RowHalfWidth + Index * (RowHalfWidth * 2.f / RowBulbs);
			AddOnSign(NextBulbs(), FVector(BulbX, Y, Side * (SignHeight / 2.f - 15.f)), BulbSize);
		}
	}

	// Up the inner edge of both posts, stopping below the sign.
	for (const float Side : {-1.f, 1.f})
	{
		for (float Z = 40.f; Z < OpeningTop - 50.f; Z += BulbSpacing)
		{
			Add(NextBulbs(), FVector(FrameX + BulbX, Side * (OpeningHalfWidth + 15.f), Z), BulbSize);
		}
	}

	// A row of small flags hanging from the sign. Cones point up, so they are turned upside down and squashed flat.
	constexpr float FlagWidth = 48.f;
	constexpr float FlagHeight = 38.f;
	constexpr float FlagSpacing = 56.f;
	const EBoothPart FlagParts[] = {EBoothPart::PurpleCone, EBoothPart::GoldCone, EBoothPart::RedCone};
	const FQuat UpsideDown(FVector::ForwardVector, UE_PI);
	const float FlagZ = -(SignHeight / 2.f + 6.f + FlagHeight / 2.f);

	int32 FlagIndex = 0;
	for (float Y = -SignHalfWidth + FlagSpacing / 2.f; Y < SignHalfWidth; Y += FlagSpacing)
	{
		AddOnSign(
			FlagParts[FlagIndex++ % UE_ARRAY_COUNT(FlagParts)],
			FVector(BulbX, Y, FlagZ),
			FVector(4.f, FlagWidth, FlagHeight),
			UpsideDown
		);
	}
}

/**
 * Purple curtains just behind the posts, at both ends of the ducks' path.
 */
void ADuckShootingBooth::BuildCurtains()
{
	constexpr int32 Folds = 5;
	constexpr float FoldWidth = 26.f;
	constexpr float FoldDiameter = 36.f;

	for (const float Side : {-1.f, 1.f})
	{
		for (int32 Index = 0; Index < Folds; Index++)
		{
			// Every other fold sits a little further back, so the curtain looks gathered.
			const float X = FrameX + 45.f + (Index % 2) * 18.f;
			const float Y = Side * (OpeningHalfWidth - 10.f - Index * FoldWidth);
			Add(EBoothPart::Curtain, FVector(X, Y, OpeningTop / 2.f), FVector(FoldDiameter, FoldDiameter, OpeningTop));
		}
	}
}

/**
 * Purple mist in front of the lower ducks and behind all of them, and the night sky's moon, clouds and far-off tents.
 */
void ADuckShootingBooth::BuildScenery()
{
	constexpr float SceneHalfWidth = 1000.f;

	// Mist in front of the lower ducks, so they look like they drift through it.
	constexpr float MistTop = 120.f;
	constexpr float MistSpacing = 80.f;
	Add(EBoothPart::Purple, FVector(MistX, 0.f, MistTop / 2.f), FVector(20.f, SceneHalfWidth * 2.f, MistTop));
	for (float Y = -SceneHalfWidth; Y <= SceneHalfWidth; Y += MistSpacing)
	{
		Add(EBoothPart::Fog, FVector(MistX - 5.f, Y, MistTop), FVector(20.f, 90.f, 50.f));
	}

	// A bank of fog behind the ducks, at two heights so the top is bumpy.
	constexpr float FogSpacing = 110.f;
	int32 FogIndex = 0;
	for (float Y = -SceneHalfWidth; Y <= SceneHalfWidth; Y += FogSpacing)
	{
		const float Z = FogIndex++ % 2 == 0 ? 170.f : 195.f;
		Add(EBoothPart::Fog, FVector(FogX, Y, Z), FVector(100.f, 160.f, 150.f));
	}

	// The moon, left of the jester, with a dark cloud drifting across it.
	Add(EBoothPart::Moon, FVector(SkyX + 10.f, -430.f, 500.f), FVector(20.f, 170.f, 170.f));
	Add(EBoothPart::Cloud, FVector(SkyX - 10.f, -480.f, 455.f), FVector(20.f, 160.f, 60.f));
	Add(EBoothPart::Cloud, FVector(SkyX - 10.f, -390.f, 440.f), FVector(20.f, 150.f, 55.f));

	// More clouds high up on both sides of the jester.
	Add(EBoothPart::Cloud, FVector(SkyX - 10.f, -230.f, 585.f), FVector(20.f, 180.f, 50.f));
	Add(EBoothPart::Cloud, FVector(SkyX - 10.f, 240.f, 590.f), FVector(20.f, 160.f, 45.f));

	// Far-off tents at both sides, seen as dark shapes.
	constexpr float TentsX = 1230.f;
	for (const float Side : {-1.f, 1.f})
	{
		Add(EBoothPart::RedCone, FVector(TentsX, Side * 880.f, 150.f), FVector(260.f, 260.f, 300.f));
		Add(EBoothPart::PurpleCone, FVector(TentsX, Side * 1100.f, 190.f), FVector(300.f, 300.f, 380.f));
	}
}

/**
 * A jester's face grinning out of the night sky behind the ducks: glowing eyes, angry brows, a red nose,
 * a wide grin full of teeth, and a two-pointed hat with bells.
 */
void ADuckShootingBooth::BuildJester()
{
	const FVector Face(SkyX, 0.f, FaceZ);

	// The head, a flat oval.
	Add(EBoothPart::Face, Face, FVector(30.f, 200.f, 220.f));

	for (const float Side : {-1.f, 1.f})
	{
		// Glowing eyes with narrow pupils.
		const FVector Eye = Face + FVector(-16.f, Side * 44.f, 32.f);
		Add(EBoothPart::Eyes, Eye, FVector(20.f, 46.f, 34.f));
		Add(EBoothPart::Night, Eye + FVector(-12.f, 0.f, 0.f), FVector(6.f, 8.f, 26.f));

		// Brows that slope down towards the nose, which makes the face look mean.
		AddBar(
			EBoothPart::Night,
			Face + FVector(-24.f, Side * 18.f, 46.f),
			Face + FVector(-24.f, Side * 78.f, 66.f),
			11.f
		);

		// One point of the hat, purple on the left and red on the right, with a bell that blinks with the bulbs.
		const FVector HatBase = Face + FVector(0.f, Side * 50.f, 85.f);
		const FVector HatDirection = FVector(0.f, Side, 0.1f).GetSafeNormal();
		constexpr float HatLength = 150.f;
		Add(
			Side < 0.f ? EBoothPart::PurpleCone : EBoothPart::RedCone,
			HatBase + HatDirection * HatLength / 2.f,
			FVector(30.f, 90.f, HatLength),
			FRotationMatrix::MakeFromZX(HatDirection, FVector::ForwardVector).ToQuat()
		);
		Add(EBoothPart::BulbsA, HatBase + HatDirection * HatLength, FVector(20.f, 26.f, 26.f));
	}

	Add(EBoothPart::Nose, Face + FVector(-20.f, 0.f, -8.f), FVector(40.f, 44.f, 44.f));

	// A grin that curves up at the ends, with a row of teeth above and below.
	constexpr int32 HalfTeeth = 4;
	constexpr float ToothSpacing = 17.f;
	for (int32 Index = -HalfTeeth; Index <= HalfTeeth; Index++)
	{
		const float Y = Index * ToothSpacing;
		const FVector Mouth = Face + FVector(-18.f, Y, -58.f + 0.006f * Y * Y);

		Add(EBoothPart::Night, Mouth, FVector(8.f, ToothSpacing + 1.f, 30.f));
		for (const float Row : {-1.f, 1.f})
		{
			Add(EBoothPart::Bone, Mouth + FVector(-5.f, 0.f, Row * 9.5f), FVector(6.f, 12.f, 11.f));
		}
	}
}

/**
 * A Ferris wheel with neon lights, right of the jester. The wheel's shapes are placed from its middle
 * and turn with the WheelPivot. Its legs stand still.
 */
void ADuckShootingBooth::BuildWheel()
{
	constexpr int32 WheelLights = 12;

	Add(EBoothPart::WheelLights, FVector::ZeroVector, FVector(14.f, 34.f, 34.f));

	for (int32 Index = 0; Index < WheelLights; Index++)
	{
		const float Angle = Index * 2.f * UE_PI / WheelLights;
		const FVector OnRim(0.f, FMath::Cos(Angle) * WheelRadius, FMath::Sin(Angle) * WheelRadius);

		Add(EBoothPart::WheelLights, OnRim, FVector(12.f, 20.f, 20.f));

		// One spoke goes straight across the wheel, so only half of the lights need one.
		if (Index < WheelLights / 2)
		{
			AddBar(EBoothPart::WheelSpokes, -OnRim, OnRim, 4.f);
		}
	}

	// Two legs from the middle of the wheel down into the fog.
	const FVector Behind(8.f, 0.f, 0.f);
	for (const float Side : {-1.f, 1.f})
	{
		AddBar(EBoothPart::Purple, WheelCenter + Behind, FVector(WheelCenter.X + Behind.X, WheelCenter.Y + Side * 75.f, 290.f), 8.f);
	}
}

/**
 * Adds one shape to a group.
 * @param Part The group, which decides the shape's mesh and color
 * @param Center Where the middle of the shape is
 * @param Size How big the shape is along its own X, Y and Z
 * @param Rotation How the shape is turned
 */
void ADuckShootingBooth::Add(EBoothPart Part, const FVector& Center, const FVector& Size, const FQuat& Rotation)
{
	const int32 Index = static_cast<int32>(Part);
	if (Shapes.IsValidIndex(Index) && Shapes[Index])
	{
		Shapes[Index]->AddInstance(FTransform(Rotation, Center, Size / ShapeSize));
	}
}

/**
 * Adds a straight bar between two points.
 * @param Part The group, which must be made of cubes
 * @param From Where the bar starts
 * @param To Where the bar ends
 * @param Thickness How thick the bar is
 */
void ADuckShootingBooth::AddBar(EBoothPart Part, const FVector& From, const FVector& To, float Thickness)
{
	// The cube is stretched along its Y axis, which is turned to point from one end to the other.
	const FVector Along = To - From;
	const FQuat Rotation = FRotationMatrix::MakeFromYX(Along, FVector::ForwardVector).ToQuat();

	Add(Part, (From + To) / 2.f, FVector(Thickness, Along.Size(), Thickness), Rotation);
}

/**
 * Changes the color of every shape in a group.
 * @param Part The group
 * @param Color The new color
 */
void ADuckShootingBooth::SetColor(EBoothPart Part, const FLinearColor& Color)
{
	static const FName ColorParameter(TEXT("Color"));

	const int32 Index = static_cast<int32>(Part);
	if (ShapeMaterials.IsValidIndex(Index) && ShapeMaterials[Index])
	{
		ShapeMaterials[Index]->SetVectorParameterValue(ColorParameter, Color);
	}
}

/**
 * Swaps which half of the bulbs is lit. Now and then the jester shuts its eyes until the next blink.
 * Only for looks, so every player's machine picks its own moments.
 */
void ADuckShootingBooth::BlinkBulbs()
{
	bBulbsSwapped = !bBulbsSwapped;

	const FLinearColor& LitBulbColor = PartInfos[static_cast<int32>(EBoothPart::BulbsA)].Color;
	SetColor(EBoothPart::BulbsA, bBulbsSwapped ? DarkBulbColor : LitBulbColor);
	SetColor(EBoothPart::BulbsB, bBulbsSwapped ? LitBulbColor : DarkBulbColor);

	const bool bEyesShut = FMath::FRand() < ShutEyesChance;
	SetColor(EBoothPart::Eyes, bEyesShut ? ShutEyeColor : PartInfos[static_cast<int32>(EBoothPart::Eyes)].Color);
}

#undef LOCTEXT_NAMESPACE
