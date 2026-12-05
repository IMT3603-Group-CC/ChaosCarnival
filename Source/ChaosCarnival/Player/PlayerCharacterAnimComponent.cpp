#include "Player/PlayerCharacterAnimComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

UPlayerCharacterAnimComponent::UPlayerCharacterAnimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPlayerCharacterAnimComponent::SetAnimations(UAnimSequence* Idle, UAnimSequence* Moving, UAnimSequence* Run,
	UAnimSequence* Push)
{
	IdleAnimation = Idle;
	MovingAnimation = Moving;
	RunAnimation = Run;
	PushAnimation = Push;
	PlayingAnimation = nullptr;
	PushTimeLeft = 0.0f;
	UpdateAnimation();
}

void UPlayerCharacterAnimComponent::PlayPush()
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh || !PushAnimation)
	{
		return;
	}

	Mesh->PlayAnimation(PushAnimation, false);
	Mesh->SetPlayRate(1.0f);
	PlayingAnimation = PushAnimation;
	PushTimeLeft = PushAnimation->GetPlayLength();
}

void UPlayerCharacterAnimComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Let the push finish before going back to idle, walk or run.
	if (PushTimeLeft > 0.0f)
	{
		PushTimeLeft -= DeltaTime;
		if (PushTimeLeft > 0.0f)
		{
			return;
		}
	}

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
	const bool bRunning = RunAnimation && Speed > RunSpeed;
	const bool bWalking = !bRunning && MovingAnimation && Speed > MovingSpeed;

	UAnimSequence* Animation = bRunning ? RunAnimation : bWalking ? MovingAnimation : IdleAnimation;
	if (!Animation)
	{
		return;
	}
	if (Animation != PlayingAnimation)
	{
		Mesh->PlayAnimation(Animation, true);
		PlayingAnimation = Animation;
	}

	// Speed the steps up or down to the pawn's speed, so the feet do not slide.
	float PlayRate = 1.0f;
	if (bRunning)
	{
		PlayRate = FMath::Min(Speed / RunAnimationSpeed, MaxRunPlayRate);
	}
	else if (bWalking)
	{
		PlayRate = FMath::Clamp(Speed / WalkAnimationSpeed, 1.0f, MaxWalkPlayRate);
	}
	Mesh->SetPlayRate(PlayRate);
}
