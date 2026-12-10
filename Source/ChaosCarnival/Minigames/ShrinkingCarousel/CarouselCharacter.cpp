#include "CarouselCharacter.h"
#include "Audio/GameSounds.h"

#include "Minigames/ShrinkingCarousel/CarouselHudWidget.h"
#include "Minigames/ShrinkingCarousel/CarouselPlatform.h"
#include "Minigames/ShrinkingCarousel/ShrinkingCarouselMinigame.h"
#include "Player/PlayerCharacterAnimComponent.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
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
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"

namespace
{
	/** Higher than the board's controls, so the carousel controls win while both are added. */
	constexpr int32 InputMappingPriority = 1;

	/** The server allows shoves a little earlier than the cooldown, because of network timing. */
	constexpr double CooldownSlack = 0.2;

	/** Above the board's HUD and its panels, below popups like the match results. */
	constexpr int32 CarouselHudZOrder = 50;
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

	ShoveSound = TSoftObjectPtr<USoundBase>(
		FSoftObjectPath(TEXT("/Game/Minigames/ShrinkingCarousel/Sounds/S_Carousel_Shove.S_Carousel_Shove")));
	FallSound = TSoftObjectPtr<USoundBase>(
		FSoftObjectPath(TEXT("/Game/Minigames/ShrinkingCarousel/Sounds/S_Carousel_Fall.S_Carousel_Fall")));
}

/**
 * Shoves nearby players away, if the cooldown has run out.
 */
void ACarouselCharacter::Shove()
{
	if (!CanPlay() || GetShoveCooldownRemaining() > 0.f)
	{
		return;
	}

	LastShoveTime = GetWorld()->GetTimeSeconds();

	// Shown and heard at once on this player's machine. The other machines get it when the shove reaches them.
	PlayShoveEffects();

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

bool ACarouselCharacter::CanPlay() const
{
	if (bFellOff)
	{
		return false;
	}

	// Without a minigame (only the carousel in the level), players can always move.
	const AShrinkingCarouselMinigame* CurrentMinigame = Minigame.Get();
	return !CurrentMinigame || CurrentMinigame->IsPlaying();
}

/**
 * Finds the carousel once its level has loaded, turns off the board's sky for the player in the tent,
 * plays the fall sound once this player drops below the carousel,
 * and checks on the server whether they have dropped far enough to count as fallen off.
 */
void ACarouselCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!Carousel.IsValid() && !FindCarousel())
	{
		return;
	}

	if (IsLocallyControlled() && !bBoardSkyHidden)
	{
		HideBoardSky();
	}

	// Every machine checks for itself, so everyone hears it as soon as the player goes over the edge.
	if (!bFallSoundPlayed && GetActorLocation().Z < CarouselHeight - FallSoundDepth)
	{
		bFallSoundPlayed = true;
		PlayFallSound();
	}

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

	if (IsLocallyControlled())
	{
		ShowHud();
	}
	else
	{
		// Leaving the tent, for example back to the board: the board needs its sky again.
		HideHud();
		RestoreBoardSky();
	}
}

void ACarouselCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Loaded now, so the first shove or fall does not stall the game while loading the sound.
	ShoveSound.LoadSynchronous();
	FallSound.LoadSynchronous();

	FindCarousel();
}

void ACarouselCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveInputMapping();
	HideHud();
	RestoreBoardSky();

	Super::EndPlay(EndPlayReason);
}

/**
 * Runs relative to the camera: up on the stick or W runs away from the camera, whichever way the carousel has turned.
 */
void ACarouselCharacter::Move(const FInputActionValue& Value)
{
	if (!CanPlay())
	{
		return;
	}

	const FVector2D Input2D = Value.Get<FVector2D>();
	const FRotator CameraYawRotation(0.0, Camera->GetComponentRotation().Yaw, 0.0);

	AddMovementInput(CameraYawRotation.RotateVector(FVector::ForwardVector), Input2D.Y);
	AddMovementInput(CameraYawRotation.RotateVector(FVector::RightVector), Input2D.X);
}

void ACarouselCharacter::ServerShove_Implementation()
{
	// The server keeps its own cooldown, so a player cannot shove faster by sending more requests.
	const double Now = GetWorld()->GetTimeSeconds();
	if (!CanPlay() || Now - LastShoveTime < ShoveCooldown - CooldownSlack)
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

	// The shoving player's own machine already pushed in Shove().
	if (!IsLocallyControlled())
	{
		PlayShoveEffects();
	}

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
 * Plays the character's push and the shove sound. Only players shown as a carnival character have a push.
 */
void ACarouselCharacter::PlayShoveEffects()
{
	if (UPlayerCharacterAnimComponent* Animation = FindComponentByClass<UPlayerCharacterAnimComponent>())
	{
		Animation->PlayPush();
	}

	if (USoundBase* Sound = ShoveSound.Get())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), ShoveVolume);
	}
	UGameSounds::Play(this, UGameSounds::Get().Shove);
}

/**
 * Plays the fall sound attached to the player, so it follows them down. It stops if the player is removed,
 * like when the minigame ends.
 */
void ACarouselCharacter::PlayFallSound()
{
	UGameSounds::Play(this, UGameSounds::Get().Fall);
	if (USoundBase* Sound = FallSound.Get())
	{
		UGameplayStatics::SpawnSoundAttached(
			Sound,
			GetRootComponent(),
			NAME_None,
			FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset,
			true,
			FallVolume
		);
	}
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
 * Looks for the carousel. Once found, puts the camera above its middle, looking down at an angle so every player
 * sees the whole carousel, and remembers its height for falling off.
 *
 * @return true if the carousel was found
 */
bool ACarouselCharacter::FindCarousel()
{
	TActorIterator<ACarouselPlatform> FoundCarousel(GetWorld());
	if (!FoundCarousel)
	{
		return false;
	}

	Carousel = *FoundCarousel;

	// The minigame is in the same level, so it has loaded too.
	TActorIterator<AShrinkingCarouselMinigame> FoundMinigame(GetWorld());
	Minigame = FoundMinigame ? *FoundMinigame : nullptr;

	const FVector Centre = FoundCarousel->GetActorLocation();
	CarouselHeight = Centre.Z;

	const FVector Offset = FRotator(0.0, CameraYaw, 0.0).RotateVector(FVector(-CameraDistance, 0.0, CameraHeight));
	const FVector CameraLocation = Centre + Offset;
	Camera->SetWorldLocationAndRotation(CameraLocation, (Centre - CameraLocation).Rotation());

	return true;
}

/**
 * Turns off the board's sun, sky light, sky, fog and clouds on this machine. They light up the inside of the tent,
 * which then looks different on the board than when its level is played on its own.
 * Only things outside the carousel's level are turned off, so the tent's own lights stay on.
 */
void ACarouselCharacter::HideBoardSky()
{
	bBoardSkyHidden = true;

	const ULevel* CarouselLevel = Carousel.IsValid() ? Carousel->GetLevel() : nullptr;

	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->GetLevel() == CarouselLevel)
		{
			continue;
		}

		TInlineComponentArray<USceneComponent*> SceneComponents(*It);
		for (USceneComponent* SceneComponent : SceneComponents)
		{
			const bool bIsSky =
				SceneComponent->IsA<UDirectionalLightComponent>() ||
				SceneComponent->IsA<USkyLightComponent>() ||
				SceneComponent->IsA<USkyAtmosphereComponent>() ||
				SceneComponent->IsA<UExponentialHeightFogComponent>() ||
				SceneComponent->IsA<UVolumetricCloudComponent>();

			if (bIsSky && SceneComponent->IsVisible())
			{
				SceneComponent->SetVisibility(false);
				HiddenBoardSky.Add(SceneComponent);
			}
		}
	}
}

/**
 * Shows the minigame HUD on the screen of the player controlling this character.
 */
void ACarouselCharacter::ShowHud()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (Hud || !PlayerController || !PlayerController->IsLocalController())
	{
		return;
	}

	if (!HudClass)
	{
		UE_LOG(LogTemp, Error, TEXT("CarouselCharacter %s: set the HUD Class to WBP_CarouselHud."), *GetName());
		return;
	}

	Hud = CreateWidget<UCarouselHudWidget>(PlayerController, HudClass);
	if (Hud)
	{
		Hud->SetCharacter(this);
		Hud->AddToViewport(CarouselHudZOrder);
	}
}

void ACarouselCharacter::HideHud()
{
	if (Hud)
	{
		Hud->RemoveFromParent();
		Hud = nullptr;
	}
}

/**
 * Turns the board's sky back on, for example when the player goes back to the board.
 */
void ACarouselCharacter::RestoreBoardSky()
{
	for (const TWeakObjectPtr<USceneComponent>& HiddenComponent : HiddenBoardSky)
	{
		if (USceneComponent* SceneComponent = HiddenComponent.Get())
		{
			SceneComponent->SetVisibility(true);
		}
	}

	HiddenBoardSky.Reset();
	bBoardSkyHidden = false;
}
