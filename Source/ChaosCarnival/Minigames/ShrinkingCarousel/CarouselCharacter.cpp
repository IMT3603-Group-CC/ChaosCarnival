#include "CarouselCharacter.h"

#include "Minigames/ShrinkingCarousel/CarouselPlatform.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** Higher than the board's controls, so the carousel controls win while both are added. */
	constexpr int32 InputMappingPriority = 1;

	/** The server allows shoves a little earlier than the cooldown, because of network timing. */
	constexpr double CooldownSlack = 0.2;
}

ACarouselCharacter::ACarouselCharacter()
{
	// Turn towards the way the player runs, not the way the camera looks.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0, 720.0, 0.0);
	Movement->MaxWalkSpeed = 500.f;
	Movement->AirControl = 0.3f;

	// The camera stays where it is put, instead of following the character around the spinning carousel.
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->bUsePawnControlRotation = false;
}

/**
 * Shoves nearby players away, if the cooldown has run out.
 */
void ACarouselCharacter::Shove()
{
	if (bFellOff || GetShoveCooldownRemaining() > 0.f)
	{
		return;
	}

	LastShoveTime = GetWorld()->GetTimeSeconds();

	if (HasAuthority())
	{
		PerformShove();
	}
	else
	{
		ServerShove();
	}
}

float ACarouselCharacter::GetShoveCooldownRemaining() const
{
	const double SinceLastShove = GetWorld()->GetTimeSeconds() - LastShoveTime;
	return FMath::Max(0.f, ShoveCooldown - static_cast<float>(SinceLastShove));
}

/**
 * Checks on the server whether this player has dropped far enough below the carousel to count as fallen off.
 */
void ACarouselCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority() && !bFellOff && GetActorLocation().Z < CarouselHeight - FallOffDepth)
	{
		bFellOff = true;
		ForceNetUpdate();
		ApplyFellOff();
	}
}

void ACarouselCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ACarouselCharacter, bFellOff);
}

void ACarouselCharacter::OnRep_FellOff()
{
	if (bFellOff)
	{
		ApplyFellOff();
	}
}

/**
 * Freezes and hides the character where it is, instead of letting it fall forever.
 * The camera does not move with the character, so the player keeps watching the arena.
 */
void ACarouselCharacter::ApplyFellOff()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();

	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);

	OnFellOff.Broadcast(this);
}

/**
 * Connects the move and shove input.
 */
void ACarouselCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOG(LogTemp, Error, TEXT("CarouselCharacter: needs Enhanced Input to move and shove."));
		return;
	}

	if (MoveAction)
	{
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ACarouselCharacter::Move);
	}

	if (ShoveAction)
	{
		EnhancedInput->BindAction(ShoveAction, ETriggerEvent::Started, this, &ACarouselCharacter::Shove);
	}

	if (!MoveAction || !ShoveAction || !InputMapping)
	{
		UE_LOG(LogTemp, Error, TEXT("CarouselCharacter %s: set Input Mapping, Move Action and Shove Action."), *GetName());
	}
}

void ACarouselCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	RemoveInputMapping();
	AddInputMapping();
}

void ACarouselCharacter::BeginPlay()
{
	Super::BeginPlay();

	PlaceCamera();
}

void ACarouselCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveInputMapping();

	Super::EndPlay(EndPlayReason);
}

/**
 * Runs relative to the camera: up on the stick or W runs away from the camera, whichever way the carousel has turned.
 */
void ACarouselCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Input2D = Value.Get<FVector2D>();
	const FRotator CameraYawRotation(0.0, Camera->GetComponentRotation().Yaw, 0.0);

	AddMovementInput(CameraYawRotation.RotateVector(FVector::ForwardVector), Input2D.Y);
	AddMovementInput(CameraYawRotation.RotateVector(FVector::RightVector), Input2D.X);
}

void ACarouselCharacter::ServerShove_Implementation()
{
	// The server keeps its own cooldown, so a player cannot shove faster by sending more requests.
	const double Now = GetWorld()->GetTimeSeconds();
	if (bFellOff || Now - LastShoveTime < ShoveCooldown - CooldownSlack)
	{
		return;
	}

	LastShoveTime = Now;
	PerformShove();
}

/**
 * Pushes every other carousel player within the shove radius straight away from this player. Server only.
 */
void ACarouselCharacter::PerformShove()
{
	const FVector From = GetActorLocation();
	TArray<ACarouselCharacter*> HitCharacters;

	for (TActorIterator<ACarouselCharacter> It(GetWorld()); It; ++It)
	{
		ACarouselCharacter* Other = *It;
		if (Other == this || Other->HasFallenOff())
		{
			continue;
		}

		FVector Away = Other->GetActorLocation() - From;
		Away.Z = 0.0;

		const double Distance = Away.Size();
		if (Distance > ShoveRadius)
		{
			continue;
		}

		// Standing right on top of each other: push the way this player faces.
		const FVector Direction = Distance > KINDA_SMALL_NUMBER ? Away / Distance : GetActorForwardVector();
		const FVector ShoveVelocity = Direction * ShoveStrength + FVector::UpVector * ShoveLift;

		Other->LaunchCharacter(ShoveVelocity, true, true);
		if (!Other->IsLocallyControlled())
		{
			Other->ClientLaunch(ShoveVelocity);
		}

		HitCharacters.Add(Other);
	}

	MulticastShove(HitCharacters);
}

void ACarouselCharacter::MulticastShove_Implementation(const TArray<ACarouselCharacter*>& HitCharacters)
{
#if ENABLE_DRAW_DEBUG
	// A stand-in until the shove has a real effect: a ring showing how far it reaches.
	DrawDebugCircle(
		GetWorld(),
		GetActorLocation() - FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 5.0),
		ShoveRadius,
		32,
		HitCharacters.IsEmpty() ? FColor::White : FColor::Orange,
		false,
		0.3f,
		0,
		4.f,
		FVector::ForwardVector,
		FVector::RightVector,
		false
	);
#endif

	OnShove();

	for (ACarouselCharacter* HitCharacter : HitCharacters)
	{
		if (HitCharacter)
		{
			HitCharacter->OnShoved();
		}
	}
}

void ACarouselCharacter::ClientLaunch_Implementation(FVector_NetQuantize10 ShoveVelocity)
{
	LaunchCharacter(ShoveVelocity, true, true);
}

/**
 * Adds the carousel controls on the machine of the player controlling this character.
 */
void ACarouselCharacter::AddInputMapping()
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !PlayerController->IsLocalController() || !InputMapping)
	{
		return;
	}

	ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();
	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
	{
		InputSubsystem->AddMappingContext(InputMapping, InputMappingPriority);
		InputMappingPlayer = LocalPlayer;
	}
}

void ACarouselCharacter::RemoveInputMapping()
{
	ULocalPlayer* LocalPlayer = InputMappingPlayer.Get();
	InputMappingPlayer.Reset();

	if (!LocalPlayer || !InputMapping)
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
	{
		InputSubsystem->RemoveMappingContext(InputMapping);
	}
}

/**
 * Puts the camera above the middle of the carousel, looking down at an angle, so every player sees the whole carousel.
 */
void ACarouselCharacter::PlaceCamera()
{
	TActorIterator<ACarouselPlatform> Carousel(GetWorld());
	const FVector Centre = Carousel ? Carousel->GetActorLocation() : GetActorLocation();
	CarouselHeight = Centre.Z;

	const FVector Offset = FRotator(0.0, CameraYaw, 0.0).RotateVector(FVector(-CameraDistance, 0.0, CameraHeight));
	const FVector CameraLocation = Centre + Offset;

	Camera->SetWorldLocationAndRotation(CameraLocation, (Centre - CameraLocation).Rotation());
}
