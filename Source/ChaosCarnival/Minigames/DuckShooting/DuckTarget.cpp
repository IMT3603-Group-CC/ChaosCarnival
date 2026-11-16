#include "DuckTarget.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

/**
 * The duck's groups of shapes. Every shape in a group has the same mesh and color.
 */
enum class EDuckPart : uint8
{
	// Spheres
	Yellow,
	Orange,
	Red,
	White,
	Black,
	Gold,

	// Cones
	Hat,

	Count
};

namespace
{
	struct FDuckPartInfo
	{
		const TCHAR* Name;

		// True for a group of cones, false for spheres.
		bool bCones;

		FLinearColor Color;
	};

	// In the same order as EDuckPart. Yellow and Hat get their colors from the duck's settings instead.
	const FDuckPartInfo DuckPartInfos[] = {
		{TEXT("YellowShapes"), false, FLinearColor(1.f, 0.8f, 0.05f)},
		{TEXT("OrangeShapes"), false, FLinearColor(1.f, 0.35f, 0.02f)},
		{TEXT("RedShapes"), false, FLinearColor(0.85f, 0.03f, 0.03f)},
		{TEXT("WhiteShapes"), false, FLinearColor(0.95f, 0.93f, 0.88f)},
		{TEXT("BlackShapes"), false, FLinearColor(0.02f, 0.02f, 0.02f)},
		{TEXT("GoldShapes"), false, FLinearColor(1.f, 0.6f, 0.05f)},
		{TEXT("HatShapes"), true, FLinearColor(0.45f, 0.08f, 0.75f)},
	};

	static_assert(
		UE_ARRAY_COUNT(DuckPartInfos) == static_cast<int32>(EDuckPart::Count),
		"DuckPartInfos needs one entry for each EDuckPart."
	);

	// Engine basic shapes are 100 units across.
	constexpr float DuckShapeSize = 100.f;

	// The box shots hit, around the whole duck from the bottom of its body to the top of its hat.
	const FVector HitBoxCenter(-4.f, 0.f, 42.f);
	const FVector HitBoxExtent(52.f, 46.f, 76.f);
}

ADuckTarget::ADuckTarget()
{
	PrimaryActorTick.bCanEverTick = true;

	// Only whether the duck is down is sent. Every machine moves the duck itself.
	bReplicates = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Duck = CreateDefaultSubobject<USceneComponent>(TEXT("Duck"));
	Duck->SetupAttachment(Root);

	// Shots are traced on the Visibility channel, so that is all the box blocks.
	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Duck);
	HitBox->SetRelativeLocation(HitBoxCenter);
	HitBox->InitBoxExtent(HitBoxExtent);
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicShapeMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")
	);
	ShapeMaterial = BasicShapeMaterial.Object;

	// The shapes are only what the duck looks like. The hit box is what shots hit.
	for (const FDuckPartInfo& Info : DuckPartInfos)
	{
		UInstancedStaticMeshComponent* Group = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Info.Name);
		Group->SetupAttachment(Duck);
		Group->SetStaticMesh(Info.bCones ? Cone.Object : Sphere.Object);
		Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Group->SetCanEverAffectNavigation(false);
		Shapes.Add(Group);
	}

	// The default hit sound. Pick another in the Details panel.
	HitSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Minigames/DuckShooting/Sounds/TargetHitSoundEffect.TargetHitSoundEffect")));
}

/**
 * Builds the duck again for the game, so it never depends on what the editor saved.
 */
void ADuckTarget::BeginPlay()
{
	Super::BeginPlay();

	BuildDuck();

	// The duck may already be down when a player's machine starts it. No sound, since nobody just shot it.
	UpdateKnockedDownLook();
}

/**
 * Moves the duck along its path. The path goes from one end to the other and back, using the server's clock.
 */
void ADuckTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (TravelDistance <= 0.f)
	{
		return;
	}

	// How far through one trip there and back the duck is, from 0 to 1.
	const double TripLength = 2.0 * TravelDistance;
	const double Trip = FMath::Frac(GetServerTime() * Speed / TripLength + StartOffset);

	// 0 to 1 on the way there, 1 to 0 on the way back.
	const float Alpha = static_cast<float>(Trip < 0.5 ? Trip * 2.0 : 2.0 - Trip * 2.0);

	const float Offset = FMath::Lerp(-TravelDistance / 2.f, TravelDistance / 2.f, Alpha);
	Duck->SetRelativeLocation(FVector(0.f, Offset, 0.f));
}

/**
 * Knocks the duck down and stands it back up after RespawnDelay.
 * @return True if the duck was knocked down
 */
bool ADuckTarget::TryKnockDown()
{
	if (!HasAuthority() || bKnockedDown)
	{
		return false;
	}

	bKnockedDown = true;

	// OnRep only runs on clients, so the server (the host's screen) updates itself.
	OnRep_KnockedDown();

	GetWorldTimerManager().SetTimer(StandUpTimer, this, &ADuckTarget::StandUp, RespawnDelay, false);
	return true;
}

/**
 * Stands the duck back up so it can be shot again.
 */
void ADuckTarget::StandUp()
{
	bKnockedDown = false;
	OnRep_KnockedDown();
}

/**
 * Shows that the duck went down or stood up. Runs on every player's machine, so everyone hears the hit.
 */
void ADuckTarget::OnRep_KnockedDown()
{
	UpdateKnockedDownLook();

	if (!bKnockedDown)
	{
		return;
	}

	if (USoundBase* Sound = HitSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Duck->GetComponentLocation());
	}
}

/**
 * Hides every part of the duck while it is down, and turns off its hit box so shots go through it.
 */
void ADuckTarget::UpdateKnockedDownLook()
{
	Duck->SetVisibility(!bKnockedDown, true);
	HitBox->SetCollisionEnabled(bKnockedDown ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
}

/**
 * @return The server's game time, which every machine knows
 */
double ADuckTarget::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	if (GameState)
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World ? World->GetTimeSeconds() : 0.0;
}

void ADuckTarget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(StandUpTimer);
	Super::EndPlay(EndPlayReason);
}

void ADuckTarget::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADuckTarget, bKnockedDown);
}

// ---------------------------------------------------------------------------
// The duck's look: the clown rubber duck, built from the engine's basic shapes.
// Nothing here changes how the duck moves or gets shot.
// ---------------------------------------------------------------------------

/**
 * Builds the duck in the editor, so it can be seen while placing it.
 */
void ADuckTarget::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildDuck();
}

/**
 * Places every shape of the duck and sets the colors.
 * The duck faces the players, who are on the -X side. Sizes are depth (X), width (Y) and height (Z).
 */
void ADuckTarget::BuildDuck()
{
	for (UInstancedStaticMeshComponent* Group : Shapes)
	{
		if (Group)
		{
			Group->ClearInstances();
		}
	}

	// The rubber duck: a body with a wing on each side and a tail, and a head with a beak.
	Add(EDuckPart::Yellow, FVector::ZeroVector, FVector(78.f, 84.f, 58.f));
	Add(EDuckPart::Yellow, FVector(38.f, 0.f, 16.f), FVector(24.f, 26.f, 24.f));

	const FVector Head(-12.f, 0.f, 40.f);
	Add(EDuckPart::Yellow, Head, FVector(58.f, 60.f, 58.f));
	Add(EDuckPart::Orange, Head + FVector(-32.f, 0.f, -5.f), FVector(34.f, 36.f, 12.f));
	Add(EDuckPart::Orange, Head + FVector(-28.f, 0.f, -13.f), FVector(26.f, 30.f, 9.f));

	// The clown: a red nose on top of the beak, and two red buttons down the chest.
	Add(EDuckPart::Red, Head + FVector(-38.f, 0.f, 5.f), FVector(15.f));
	Add(EDuckPart::Red, FVector(-38.f, 0.f, -6.f), FVector(11.f));
	Add(EDuckPart::Red, FVector(-32.f, 0.f, -18.f), FVector(11.f));

	for (const float Side : {-1.f, 1.f})
	{
		Add(EDuckPart::Yellow, FVector(4.f, Side * 40.f, -4.f), FVector(44.f, 12.f, 28.f));

		// White eye makeup with a small pupil.
		Add(EDuckPart::White, Head + FVector(-25.f, Side * 12.f, 10.f), FVector(8.f, 16.f, 20.f));
		Add(EDuckPart::Black, Head + FVector(-29.f, Side * 12.f, 9.f), FVector(6.f, 7.f, 9.f));

		// A brow that slopes down towards the nose, the same mean look as the booth's jester.
		const FVector BrowInner = Head + FVector(-30.f, Side * 4.f, 19.f);
		const FVector BrowOuter = Head + FVector(-30.f, Side * 19.f, 25.f);
		const FVector BrowAlong = BrowOuter - BrowInner;
		Add(
			EDuckPart::Black,
			(BrowInner + BrowOuter) / 2.f,
			FVector(5.f, BrowAlong.Size(), 5.f),
			FRotationMatrix::MakeFromYX(BrowAlong, FVector::ForwardVector).ToQuat()
		);

		// A tuft of red hair.
		Add(EDuckPart::Red, Head + FVector(-4.f, Side * 31.f, 14.f), FVector(22.f));
		Add(EDuckPart::Red, Head + FVector(0.f, Side * 34.f, 0.f), FVector(20.f));
		Add(EDuckPart::Red, Head + FVector(-2.f, Side * 27.f, 26.f), FVector(18.f));
	}

	// A ruff around the neck, as a ring of white beads.
	constexpr int32 RuffBeads = 10;
	constexpr float RuffRadius = 30.f;
	const FVector Neck = Head + FVector(4.f, 0.f, -24.f);
	for (int32 Index = 0; Index < RuffBeads; Index++)
	{
		const float Angle = Index * 2.f * UE_PI / RuffBeads;
		Add(EDuckPart::White, Neck + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * RuffRadius, FVector(15.f));
	}

	// A pointed hat that leans to one side, with a gold ball on its tip.
	constexpr float HatHeight = 44.f;
	const FVector HatCenter = Head + FVector(0.f, 0.f, 48.f);
	const FQuat HatLean(FVector::ForwardVector, 0.2f);
	Add(EDuckPart::Hat, HatCenter, FVector(30.f, 30.f, HatHeight), HatLean);
	Add(EDuckPart::Gold, HatCenter + HatLean.RotateVector(FVector(0.f, 0.f, HatHeight / 2.f + 3.f)), FVector(13.f));

	static const FName ColorParameter(TEXT("Color"));

	for (int32 Index = 0; Index < Shapes.Num() && Index < UE_ARRAY_COUNT(DuckPartInfos); Index++)
	{
		UMaterialInstanceDynamic* Material = ShapeMaterial && Shapes[Index]
			? Shapes[Index]->CreateDynamicMaterialInstance(0, ShapeMaterial)
			: nullptr;

		if (!Material)
		{
			continue;
		}

		const EDuckPart Part = static_cast<EDuckPart>(Index);
		FLinearColor Color = DuckPartInfos[Index].Color;
		if (Part == EDuckPart::Yellow)
		{
			Color = BodyColor;
		}
		else if (Part == EDuckPart::Hat)
		{
			Color = Points > 1 ? BonusHatColor : HatColor;
		}

		Material->SetVectorParameterValue(ColorParameter, Color);
	}
}

/**
 * Adds one shape to a group.
 * @param Part The group, which decides the shape's mesh and color
 * @param Center Where the middle of the shape is, from the middle of the duck's body
 * @param Size How big the shape is along its own X, Y and Z
 * @param Rotation How the shape is turned
 */
void ADuckTarget::Add(EDuckPart Part, const FVector& Center, const FVector& Size, const FQuat& Rotation)
{
	const int32 Index = static_cast<int32>(Part);
	if (Shapes.IsValidIndex(Index) && Shapes[Index])
	{
		Shapes[Index]->AddInstance(FTransform(Rotation, Center, Size / DuckShapeSize));
	}
}
