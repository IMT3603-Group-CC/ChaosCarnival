#include "Movement/BoardPawnMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "Net/UnrealNetwork.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "UObject/ConstructorHelpers.h"

UBoardPawnMovementComponent::UBoardPawnMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(
		TEXT("/Game/FAB/Animations/RPGHeroSquadAnimations/AnimalHero/Anim_Idle_Battle_AnimalHero"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Run(
		TEXT("/Game/FAB/Animations/RPGHeroSquadAnimations/AnimalHero/InPlace/Anim_RunForwardBattle_IP_AnimalHero"));
	IdleAnimation = Idle.Object;
	MovingAnimation = Run.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Spiral(TEXT("/Game/Board/Portals/M_GateSpiral.M_GateSpiral"));
	PortalPlane = Plane.Object;
	PortalMaterial = Spiral.Object;
}

void UBoardPawnMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	Mesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->bUseControllerRotationYaw = false;
	}
	if (UCharacterMovementComponent* Movement = GetOwner()->FindComponentByClass<UCharacterMovementComponent>())
	{
		Movement->DisableMovement();
	}
	// Board-game camera: keep the angle the pawn starts with (its PlayerStart's facing) and let the camera lag glide
	// after the pawn, instead of swinging round behind it every time it turns onto a new tile.
	if (USpringArmComponent* CameraArm = GetOwner()->FindComponentByClass<USpringArmComponent>())
	{
		const FRotator ArmRotation = CameraArm->GetRelativeRotation();
		CameraArm->bInheritYaw = false;
		// Absolute too: the server turns the pawn from a timer, after the arm's tick, which twitched its camera for a frame.
		CameraArm->SetUsingAbsoluteRotation(true);
		CameraArm->SetRelativeRotation(FRotator(ArmRotation.Pitch, GetOwner()->GetActorRotation().Yaw + ArmRotation.Yaw, ArmRotation.Roll));
	}
	UpdateAnimation(IsMoving());
	// On clients this component can arrive after the player's character was shown, so ask for its animations.
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		if (const AChaosCarnivalPlayerState* PlayerState = Pawn->GetPlayerState<AChaosCarnivalPlayerState>())
		{
			PlayerState->ApplyCharacterToPawn(Pawn);
		}
	}
}

void UBoardPawnMovementComponent::SetAnimations(UAnimSequence* Idle, UAnimSequence* Moving)
{
	IdleAnimation = Idle;
	MovingAnimation = Moving;
	PlayingAnimation = nullptr;
	UpdateAnimation(IsMoving());
}

void UBoardPawnMovementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBoardPawnMovementComponent, Travel);
}

double UBoardPawnMovementComponent::GetServerTime() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void UBoardPawnMovementComponent::StartTravel(const FVector& Destination, float Duration)
{
	if (!GetOwner()->HasAuthority()) return;
	Travel.bPortal = false;
	Travel.Start = GetOwner()->GetActorLocation();
	Travel.Destination = Destination;
	Travel.StartTime = GetServerTime();
	Travel.Duration = FMath::Max(Duration, 0.05f);
	const FVector Direction = (Destination - Travel.Start).GetSafeNormal2D();
	Travel.Facing = Direction.IsNearlyZero() ? GetOwner()->GetActorRotation() : Direction.Rotation();
	OnRep_Travel();
	GetOwner()->ForceNetUpdate();
}

void UBoardPawnMovementComponent::StopTravel(bool bComplete)
{
	if (!GetOwner()->HasAuthority()) return;
	if (Travel.bPortal && bComplete)
	{
		// Finish at the exit even when a timer runs before the final animation tick.
		SamplePortal(1.f);
	}
	if (!bComplete)
	{
		Travel.Destination = Travel.bPortal ? Travel.Start : GetOwner()->GetActorLocation();
	}
	Travel.bPortal = false;
	Travel.Start = Travel.Destination;
	Travel.Duration = 0.0f;
	Travel.Facing = GetOwner()->GetActorRotation();
	OnRep_Travel();
	GetOwner()->ForceNetUpdate();
}

void UBoardPawnMovementComponent::OnRep_Travel()
{
	ClearPortalVisuals();
	if (Travel.bPortal)
	{
		BeginPortalVisuals();
		SamplePortal(FMath::Clamp(static_cast<float>((GetServerTime() - Travel.StartTime) / Travel.Duration), 0.f, 1.f));
		UpdateAnimation(true);
		return;
	}
	GetOwner()->SetActorLocationAndRotation(Travel.Duration > 0.0f ? Travel.Start : Travel.Destination,
		Travel.Facing, false, nullptr, ETeleportType::TeleportPhysics);
	UpdateAnimation(IsMoving());
}

void UBoardPawnMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsMoving()) return;
	const float Alpha = FMath::Clamp(static_cast<float>((GetServerTime() - Travel.StartTime) / Travel.Duration), 0.0f, 1.0f);
	if (Travel.bPortal)
	{
		SamplePortal(Alpha);
	}
	else
	{
		GetOwner()->SetActorLocation(FMath::Lerp(Travel.Start, Travel.Destination, Alpha), false);
	}
	UpdateAnimation(Alpha < 1.0f);
}

void UBoardPawnMovementComponent::UpdateAnimation(bool bMoving)
{
	if (!Mesh) Mesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
	UAnimSequence* Animation = bMoving ? MovingAnimation : IdleAnimation;
	if (!Mesh || !Animation || PlayingAnimation == Animation || !Mesh->GetSkeletalMeshAsset()) return;
	if (Mesh->GetSkeletalMeshAsset()->GetSkeleton() != Animation->GetSkeleton()) return;
	Mesh->PlayAnimation(Animation, true);
	PlayingAnimation = Animation;
}
