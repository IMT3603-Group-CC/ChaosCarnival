#include "Movement/BoardPawnMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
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
	Travel.Destination = bComplete ? Travel.Destination : GetOwner()->GetActorLocation();
	Travel.Start = Travel.Destination;
	Travel.Duration = 0.0f;
	Travel.Facing = GetOwner()->GetActorRotation();
	OnRep_Travel();
	GetOwner()->ForceNetUpdate();
}

void UBoardPawnMovementComponent::OnRep_Travel()
{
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
	GetOwner()->SetActorLocation(FMath::Lerp(Travel.Start, Travel.Destination, Alpha), false);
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
