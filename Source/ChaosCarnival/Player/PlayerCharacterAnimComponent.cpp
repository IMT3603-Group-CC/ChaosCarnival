#include "Player/PlayerCharacterAnimComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

UPlayerCharacterAnimComponent::UPlayerCharacterAnimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPlayerCharacterAnimComponent::SetAnimations(UAnimSequence* Idle, UAnimSequence* Moving)
{
	IdleAnimation = Idle;
	MovingAnimation = Moving;
	PlayingAnimation = nullptr;
	UpdateAnimation();
}

void UPlayerCharacterAnimComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateAnimation();
}

void UPlayerCharacterAnimComponent::UpdateAnimation()
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}

	const float Speed = Character->GetVelocity().Size2D();
	const bool bMoving = MovingAnimation && Speed > MovingSpeed;
	UAnimSequence* Animation = bMoving ? MovingAnimation : IdleAnimation;
	if (!Animation)
	{
		return;
	}
	if (Animation != PlayingAnimation)
	{
		Mesh->PlayAnimation(Animation, true);
		PlayingAnimation = Animation;
	}
	Mesh->SetPlayRate(bMoving ? FMath::Clamp(Speed / WalkAnimationSpeed, 1.0f, MaxWalkPlayRate) : 1.0f);
}
