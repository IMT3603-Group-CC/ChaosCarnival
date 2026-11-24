#include "CrackableSafe.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ACrackableSafe::ACrackableSafe()
{
	bReplicates = true; bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("DoorHinge"));
	Hinge->SetupAttachment(RootComponent); Hinge->SetRelativeLocation(FVector(-64,-73,125));
	Dial = CreateDefaultSubobject<USceneComponent>(TEXT("CombinationDial"));
	Dial->SetupAttachment(Hinge); Dial->SetRelativeLocation(FVector(-29,88,12));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("SafeCamera"));
	Camera->SetupAttachment(RootComponent); Camera->SetRelativeLocation(FVector(-320,125,185));
	Camera->SetRelativeRotation(FRotator(-11,-27,0)); Camera->FieldOfView = 48;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Bevel(TEXT("/Game/Minigames/SafeCracking/Art/SM_SafeBevel.SM_SafeBevel"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Minigames/SafeCracking/Art/M_SafePaint.M_SafePaint"));
	Paint = Material.Object;
	/** Builds a collision-free mesh part in its parent's space and optionally registers it for station paint. */
	auto Part = [&](const TCHAR* Name, USceneComponent* Parent, FVector Position, FVector Size, bool Round, bool Color, FRotator Rotation = FRotator::ZeroRotator)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent); Mesh->SetStaticMesh(Round ? Cylinder.Object : (Bevel.Object ? Bevel.Object : Cube.Object));
		Mesh->SetRelativeLocation(Position); Mesh->SetRelativeScale3D(Size / 100); Mesh->SetRelativeRotation(Rotation);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Paint) Mesh->SetMaterial(0, Paint);
		if (Color) Painted.Add(Mesh);
		return Mesh;
	};
	Part(TEXT("Plinth"), RootComponent, FVector(0,0,13), FVector(175,205,26), false, false);
	// Four walls leave a genuine hollow cavity behind the opening door.
	Part(TEXT("Back"), RootComponent, FVector(58,0,125), FVector(16,170,188), false,true);
	Part(TEXT("Left"), RootComponent, FVector(0,-78,125), FVector(125,16,188), false,true);
	Part(TEXT("Right"), RootComponent, FVector(0,78,125), FVector(125,16,188), false,true);
	Part(TEXT("Top"), RootComponent, FVector(0,0,213), FVector(125,170,16), false,true);
	Part(TEXT("Bottom"), RootComponent, FVector(0,0,37), FVector(125,170,16), false,true);
	Part(TEXT("DoorFrame"), Hinge, FVector(0,73,0), FVector(23,166,184), false,false);
	Part(TEXT("RaisedDoor"), Hinge, FVector(-14,73,0), FVector(17,147,165), false,true);
	Part(TEXT("DialRim"), Hinge, FVector(-27,88,12), FVector(70,70,9),true,false,FRotator(90,0,0));
	Part(TEXT("DialFace"), Dial, FVector(-5,0,0), FVector(59,59,8),true,true,FRotator(90,0,0));
	Part(TEXT("DialGrip"), Dial, FVector(-12,0,0), FVector(28,28,14),true,false,FRotator(90,0,0));
	constexpr float TickRadius = 27.5f;
	const FVector Tip = Dial->GetRelativeLocation() + FVector(-10, 0, TickRadius);
	// The two arms meet at the outer edge of the selected tick, in the same plane.
	for (int32 Side : {-1, 1})
	{
		const FVector Arm(0, Side * 3.5f, 6.f);
		Part(Side < 0 ? TEXT("Pointer") : TEXT("PointerRight"), Hinge, Tip + Arm * .5f,
			FVector(2, 1.4f, Arm.Size()), false, false,
			FRotator(0, 0, FMath::RadiansToDegrees(FMath::Atan2(Arm.Y, Arm.Z))));
	}
	auto* MinorTicks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MinorTicks"));
	MinorTicks->SetupAttachment(Dial);
	MinorTicks->SetStaticMesh(Cube.Object);
	MinorTicks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Paint) MinorTicks->SetMaterial(0, Paint);
	for (int32 Number = 0; Number < 100; ++Number)
	{
		if (Number % 5 == 0) continue;
		const FRotator Rotation(0, 0, Number * 3.6f);
		const FVector Center = FVector(-10, 0, 0) + Rotation.RotateVector(FVector::UpVector) * (TickRadius - 1.f);
		MinorTicks->AddInstance(FTransform(Rotation, Center, FVector(.02f, .006f, .02f)));
	}
	for (int32 I = 0; I < 20; ++I)
	{
		const FRotator RadialRotation(0, 0, I * 18.f);
		const FVector Radius = RadialRotation.RotateVector(FVector::UpVector);
		const float Length = I % 2 ? 3.f : 5.f;
		const FVector Position = FVector(-10, 0, 0) + Radius * (TickRadius - Length * .5f);
		Part(*FString::Printf(TEXT("Tick%d"),I), Dial, Position, FVector(2,1.3f,Length),false,false,RadialRotation);
		if (I%2 == 0)
		{
			auto* Label = CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("Number%d"),I));
			Label->SetupAttachment(Dial); Label->SetRelativeLocation(FVector(-11,0,0) + Radius * 19.f);
			Label->SetRelativeRotation(RadialRotation.Quaternion() * FRotator(0,180,0).Quaternion()); Label->SetHorizontalAlignment(EHTA_Center);
			Label->SetVerticalAlignment(EVRTA_TextCenter); Label->SetWorldSize(4.2f);
			Label->SetText(FText::AsNumber(I*5)); Label->SetTextRenderColor(FColor(255,241,204));
		}
	}
	for (int32 I = 0; I < 2; ++I)
	{
		Part(*FString::Printf(TEXT("Hinge%d"),I), RootComponent, FVector(-70,-83,75+I*100), FVector(24,24,36),true,false);
		Part(*FString::Printf(TEXT("HandleMount%d"),I), Hinge, FVector(-29,29,-24+I*40), FVector(15,17,17),true,false,FRotator(90,0,0));
	}
	Part(TEXT("Handle"), Hinge, FVector(-39,29,-4), FVector(12,12,57),false,false);
	Part(TEXT("Prize"), RootComponent, FVector(0,0,65), FVector(38,50,20),false,false);
}

void ACrackableSafe::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const FLinearColor Colors[] = {FLinearColor(.025f,.42f,.64f),FLinearColor(.52f,.12f,.30f),FLinearColor(.58f,.22f,.065f),FLinearColor(.12f,.48f,.37f)};
	if (Paint)
	{
		auto* MI = UMaterialInstanceDynamic::Create(Paint,this);
		MI->SetVectorParameterValue(TEXT("Color"), Colors[FMath::Clamp(Station,0,3)]);
		for (UStaticMeshComponent* Mesh : Painted) Mesh->SetMaterial(0,MI);
	}
}

FVector ACrackableSafe::GetGripLocation() const
{
	return Dial->GetComponentTransform().TransformPosition(FVector(-18, 5, 0));
}

void ACrackableSafe::SetDial(float Number) { Dial->SetRelativeRotation(FRotator(0,0,-Number*3.6f)); }
void ACrackableSafe::Open() { if (HasAuthority() && !bOpen) { bOpen=true; OnRep_Open(); ForceNetUpdate(); } }
void ACrackableSafe::OnRep_Open()
{
	SetActorTickEnabled(true);
	if (GetNetMode() != NM_DedicatedServer)
		if (auto* Sound = LoadObject<USoundBase>(nullptr,TEXT("/Game/Minigames/SafeCracking/Audio/S_SafeUnlock.S_SafeUnlock"))) UGameplayStatics::PlaySoundAtLocation(this,Sound,GetActorLocation());
}
void ACrackableSafe::Tick(float Delta)
{
	Super::Tick(Delta);
	DoorAngle = FMath::FInterpTo(DoorAngle,105.f,Delta,2.2f);
	Hinge->SetRelativeRotation(FRotator(0,DoorAngle,0));
	if (DoorAngle > 104.9f) SetActorTickEnabled(false);
}
void ACrackableSafe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const { Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(ACrackableSafe,bOpen); }
