#include "DuckShooter.h"

#include "Audio/GameSounds.h"
#include "Minigames/DuckShooting/DuckShootingMinigame.h"
#include "Minigames/DuckShooting/DuckTarget.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"

namespace
{
	// Height of the camera above the spawn point. Spawn points at 100 put the eyes at 160, above a 100 high counter.
	constexpr float EyeHeight = 60.f;
}

ADuckShooter::ADuckShooter()
{
	PrimaryActorTick.bCanEverTick = false;

	// The player aims with the cursor, so the camera stays facing the way the spawn point faces.
	bUseControllerRotationYaw = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetRelativeLocation(FVector(0.f, 0.f, EyeHeight));

	// The default shot sound. Pick another in the Details panel.
	ShotSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Minigames/DuckShooting/Sounds/GunSoundEffect.GunSoundEffect")));
}

/**
 * Connects the pawn to the minigame its hits count in.
 * @param InMinigame The minigame being played
 */
void ADuckShooter::SetMinigame(ADuckShootingMinigame* InMinigame)
{
	Minigame = InMinigame;

	// Sent to the player's machine, which counts down to it.
	EndTime = InMinigame ? GetServerTime() + InMinigame->GetTimeRemaining() : 0.0;
}

/**
 * Starts the barker's countdown on this player's machine.
 * @param GoServerTime When shots start to count, in server time
 */
void ADuckShooter::ClientPlayCountdown_Implementation(double GoServerTime)
{
	UGameSounds::PlayCountdown(this, GoServerTime);
}

void ADuckShooter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ADuckShooter::Shoot);
}

/**
 * Shows the crosshair on the player's own machine when they take control, and gives back their cursor when they leave.
 * Runs on the server and on the player's machine.
 */
void ADuckShooter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	AChaosCarnivalPlayerController* PlayerController = Cast<AChaosCarnivalPlayerController>(GetController());
	if (PlayerController && PlayerController->IsLocalController())
	{
		ShowCrosshair(PlayerController);
	}
	else
	{
		HideCrosshair();
	}
}

/**
 * Shoots at whatever is under the cursor. Only ducks count, and the counter and back wall block shots.
 * Does nothing before GO.
 */
void ADuckShooter::Shoot()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !PlayerController->IsLocalController())
	{
		return;
	}

	// The server ignores shots until GO, so no bang that sounds like it counted. EndTime only arrives with GO.
	if (EndTime <= 0.0)
	{
		return;
	}

	if (USoundBase* Sound = ShotSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(this, Sound);
	}

	FHitResult Hit;
	PlayerController->GetHitResultUnderCursor(ECC_Visibility, false, Hit);

	ServerShoot(Cast<ADuckTarget>(Hit.GetActor()));
}

/**
 * Counts a shot on the server. The first player to hit a standing duck gets its points.
 * Missing too many shots in a row costs points.
 * @param Duck The duck under the player's cursor, or nullptr if the shot missed
 */
void ADuckShooter::ServerShoot_Implementation(ADuckTarget* Duck)
{
	ADuckShootingMinigame* CurrentMinigame = Minigame.Get();
	if (!CurrentMinigame || !CurrentMinigame->IsRunning())
	{
		return;
	}

	AChaosCarnivalPlayerState* Player = GetPlayerState<AChaosCarnivalPlayerState>();

	if (!Duck)
	{
		++MissStreak;

		if (MissStreak >= CurrentMinigame->GetMissesBeforePenalty())
		{
			MissStreak = 0;

			if (CurrentMinigame->RegisterMissPenalty(Player))
			{
				Score -= CurrentMinigame->GetMissPenalty();
			}
		}
		return;
	}

	// Hitting a duck ends the streak
	MissStreak = 0;

	if (CurrentMinigame->RegisterHit(Player, Duck))
	{
		Score += Duck->GetPoints();
	}
}

/**
 * Shows the mouse cursor as a crosshair and lets clicks reach the game.
 * The controller shows the cursor while any cursor request is open, so this asks it instead of setting the input mode.
 * @param PlayerController The player's controller, on their own machine
 */
void ADuckShooter::ShowCrosshair(AChaosCarnivalPlayerController* PlayerController)
{
	if (CrosshairController.Get() == PlayerController)
	{
		return;
	}

	HideCrosshair();

	CrosshairController = PlayerController;
	PrevMouseCursor = PlayerController->CurrentMouseCursor;
	PlayerController->CurrentMouseCursor = EMouseCursor::Crosshairs;

	PlayerController->AddUIInputRequest(this);
}

/**
 * Puts the cursor shape back and ends this pawn's cursor request.
 * The cursor only hides if no board panel still needs it.
 */
void ADuckShooter::HideCrosshair()
{
	AChaosCarnivalPlayerController* PlayerController = CrosshairController.Get();
	CrosshairController = nullptr;

	if (!PlayerController)
	{
		return;
	}

	PlayerController->CurrentMouseCursor = PrevMouseCursor;
	PlayerController->RemoveUIInputRequest(this);
}

void ADuckShooter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideCrosshair();
	Super::EndPlay(EndPlayReason);
}

void ADuckShooter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADuckShooter, Score);
	DOREPLIFETIME(ADuckShooter, EndTime);
	DOREPLIFETIME(ADuckShooter, MissStreak);
}

/**
 * @return The seconds left before the minigame ends, or 0 before it starts
 */
float ADuckShooter::GetTimeRemaining() const
{
	if (EndTime <= 0.0)
	{
		return 0.f;
	}

	return FMath::Max(0.f, static_cast<float>(EndTime - GetServerTime()));
}

/**
 * @return The server's game time, which every machine knows
 */
double ADuckShooter::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	if (GameState)
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World ? World->GetTimeSeconds() : 0.0;
}
