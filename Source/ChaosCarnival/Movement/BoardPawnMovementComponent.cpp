#include "Movement/BoardPawnMovementComponent.h"
#include "Audio/GameSounds.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** The pawn's character model. A Character's own mesh, not an item it holds (see UItemActionComponent). */
	USkeletalMeshComponent* FindBody(AActor* Owner)
	{
		const ACharacter* Character = Cast<ACharacter>(Owner);
		if (Character && Character->GetMesh())
		{
			return Character->GetMesh();
		}
		return Owner->FindComponentByClass<USkeletalMeshComponent>();
	}
}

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
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Fall(TEXT("/Game/Items/Carnival/CharacterActions/A_CC_AnvilFall"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Stand(TEXT("/Game/Items/Carnival/CharacterActions/A_CC_AnvilStand"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Hit(TEXT("/Game/Minigames/HighStriker/Sounds/S_HighStriker_Hit"));
	AnvilFall = Fall.Object;
	AnvilStand = Stand.Object;
	AnvilHitSound = Hit.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Spiral(TEXT("/Game/Board/Portals/M_GateSpiral.M_GateSpiral"));
	PortalPlane = Plane.Object;
	PortalMaterial = Spiral.Object;
}

void UBoardPawnMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	Mesh = FindBody(GetOwner());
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
		// Apply that now. Until then the arm still turns with the pawn, so it already looks the way set below, the
		// change is skipped and the arm keeps its default angle, which the camera jumps to the next time the pawn moves.
		CameraArm->UpdateComponentToWorld();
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

void UBoardPawnMovementComponent::PlayOneShot(UAnimSequence* Animation)
{
	if (!Mesh) Mesh = FindBody(GetOwner());
	const bool bFits = Animation && Mesh && Mesh->GetSkeletalMeshAsset()
		&& Mesh->GetSkeletalMeshAsset()->GetSkeleton() == Animation->GetSkeleton();
	OneShotAnimation = bFits ? Animation : nullptr;
	PlayingAnimation = nullptr;
	if (OneShotAnimation)
	{
		Mesh->PlayAnimation(OneShotAnimation, false);
		PlayingAnimation = OneShotAnimation;
		return;
	}
	UpdateAnimation(IsMoving());
}

void UBoardPawnMovementComponent::MulticastAnvilImpact_Implementation(bool bBlocked, bool bKnockedOut)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UGameplayStatics::PlaySoundAtLocation(this, AnvilHitSound, GetOwner()->GetActorLocation(), 1.f, 0.8f);
	if (bBlocked) return;
	bStayDown = bKnockedOut;
	PlayOneShot(AnvilFall);
}

float UBoardPawnMovementComponent::GetAnvilReactionDuration() const
{
	return AnvilFall && AnvilStand ? AnvilFall->GetPlayLength() + AnvilStand->GetPlayLength() : 0.f;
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

void UBoardPawnMovementComponent::StartTravel(const FVector& Destination, float Duration, float InitialSpeedRatio)
{
	if (!GetOwner()->HasAuthority()) return;
	Travel.bPortal = false;
	Travel.Start = GetOwner()->GetActorLocation();
	Travel.Destination = Destination;
	Travel.StartTime = GetServerTime();
	Travel.Duration = FMath::Max(Duration, 0.05f);
	Travel.InitialSpeedRatio = FMath::Clamp(InitialSpeedRatio, 0.f, 1.f);
	Travel.bKnockBack = false;
	const FVector Direction = (Destination - Travel.Start).GetSafeNormal2D();
	Travel.Facing = Direction.IsNearlyZero() ? GetOwner()->GetActorRotation() : Direction.Rotation();
	OnRep_Travel();
	GetOwner()->ForceNetUpdate();
}

void UBoardPawnMovementComponent::KnockBack(const FVector& Destination, float Duration)
{
	if (!GetOwner()->HasAuthority()) return;
	if (Duration <= 0.0f)
	{
		Travel.Destination = Destination;
		StopTravel(true);
		return;
	}
	Travel.Start = GetOwner()->GetActorLocation();
	Travel.Destination = Destination;
	Travel.StartTime = GetServerTime();
	Travel.Duration = Duration;
	Travel.Facing = GetOwner()->GetActorRotation();
	Travel.bPortal = false;
	Travel.bKnockBack = true;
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
	Travel.bKnockBack = false;
	Travel.Facing = GetOwner()->GetActorRotation();
	OnRep_Travel();
	GetOwner()->ForceNetUpdate();
}

void UBoardPawnMovementComponent::OnRep_Travel()
{
	ClearPortalVisuals();
	if (Travel.bPortal)
	{
		UGameSounds::Play(this, UGameSounds::Get().Portal);
		BeginPortalVisuals();
		SamplePortal(FMath::Clamp(static_cast<float>((GetServerTime() - Travel.StartTime) / Travel.Duration), 0.f, 1.f));
		UpdateAnimation(true);
		return;
	}
	GetOwner()->SetActorLocationAndRotation(Travel.Duration > 0.0f ? Travel.Start : Travel.Destination,
		Travel.Facing, false, nullptr, ETeleportType::TeleportPhysics);
	// A step to the next tile. A knocked-back pawn flies, so it makes no step.
	if (Travel.Duration > 0.0f && !Travel.bKnockBack)
	{
		UGameSounds::Play(this, UGameSounds::Get().BoardHop);
	}
	// A knocked-back pawn hops, it doesn't walk.
	UpdateAnimation(IsMoving() && !Travel.bKnockBack);
}

void UBoardPawnMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (OneShotAnimation && Mesh && !bStayDown && !Mesh->IsPlaying())
	{
		if (OneShotAnimation == AnvilFall) PlayOneShot(AnvilStand);
		else if (OneShotAnimation == AnvilStand) PlayOneShot(nullptr);
	}
	if (!IsMoving()) return;
	const float Alpha = FMath::Clamp(static_cast<float>((GetServerTime() - Travel.StartTime) / Travel.Duration), 0.0f, 1.0f);
	if (Travel.bPortal)
	{
		SamplePortal(Alpha);
		UpdateAnimation(Alpha < 1.0f);
		return;
	}
	const float Progress = Travel.bKnockBack ? Alpha : Alpha * FMath::Lerp(Travel.InitialSpeedRatio, 1.f, Alpha);
	FVector Location = FMath::Lerp(Travel.Start, Travel.Destination, Progress);
	if (Travel.bKnockBack)
	{
		// A hop: up and back down by the time it lands.
		Location.Z += 4.0f * KnockBackHopHeight * Alpha * (1.0f - Alpha);
		GetOwner()->SetActorLocation(Location, false);
		// The server lands it, which every machine then gets.
		if (Alpha >= 1.0f && GetOwner()->HasAuthority())
		{
			StopTravel(true);
		}
		return;
	}
	GetOwner()->SetActorLocation(Location, false);
	UpdateAnimation(Alpha < 1.0f);
}

void UBoardPawnMovementComponent::UpdateAnimation(bool bMoving)
{
	if (!Mesh) Mesh = FindBody(GetOwner());
	if (OneShotAnimation)
	{
		// The one-shot keeps playing until the pawn moves.
		if (!bMoving) return;
		OneShotAnimation = nullptr;
	}
	UAnimSequence* Animation = bMoving ? MovingAnimation : IdleAnimation;
	if (!Mesh || !Animation || PlayingAnimation == Animation || !Mesh->GetSkeletalMeshAsset()) return;
	if (Mesh->GetSkeletalMeshAsset()->GetSkeleton() != Animation->GetSkeleton()) return;
	Mesh->PlayAnimation(Animation, true);
	PlayingAnimation = Animation;
}
