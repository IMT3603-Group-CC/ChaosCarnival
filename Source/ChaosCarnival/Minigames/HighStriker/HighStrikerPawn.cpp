#include "HighStrikerPawn.h"

#include "Minigames/HighStriker/HighStrikerMinigame.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h" 
#include "Minigames/HighStriker/HighStrikerHudWidget.h"

namespace HighStrikerPawnPrivate
{
	// The engine's basic shapes are 100 cm across with the pivot in the middle.
	constexpr float ShapeSize = 100.f;
	constexpr float TowerHeight = 400.f;
}

AHighStrikerPawn::AHighStrikerPawn()
{
	using namespace HighStrikerPawnPrivate;

	// Ticks only while the ball is flying. Turned on by StartLaunchAnimation.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// Every player sees every tower, so the pawn and its position are sent to all machines.
	bReplicates = true;
	SetReplicatingMovement(true);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	TowerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tower"));
	TowerMesh->SetupAttachment(Root);
	TowerMesh->SetRelativeLocation(FVector(0.f, 0.f, TowerHeight * 0.5f));
	TowerMesh->SetRelativeScale3D(FVector(0.3f, 0.3f, TowerHeight / ShapeSize));
	TowerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BallMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	BallMesh->SetupAttachment(Root);
	BallMesh->SetRelativeLocation(FVector(-30.f, 0.f, 15.f));
	BallMesh->SetRelativeScale3D(FVector(0.3f));
	BallMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BellMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bell"));
	BellMesh->SetupAttachment(Root);
	BellMesh->SetRelativeLocation(FVector(0.f, 0.f, TowerHeight + 30.f));
	BellMesh->SetRelativeScale3D(FVector(0.6f));
	BellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetRelativeLocation(FVector(-700.f, 0.f, 200.f));
}

/**
 * Lists the properties sent from the server to every machine.
 */
void AHighStrikerPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AHighStrikerPawn, PressCount);
	DOREPLIFETIME(AHighStrikerPawn, TargetPresses);
	DOREPLIFETIME(AHighStrikerPawn, ViewCamera);
	DOREPLIFETIME(AHighStrikerPawn, TowerTransform);
	DOREPLIFETIME(AHighStrikerPawn, LaunchStartTime);
}

/**
 * Moves the tower to its spot in the row, on every machine.
 * @param InTowerTransform Where the tower stands
 */
void AHighStrikerPawn::SetTowerTransform(const FTransform& InTowerTransform)
{
	TowerTransform = InTowerTransform;
	SetActorTransform(TowerTransform, false, nullptr, ETeleportType::TeleportPhysics);
}

/**
 * Called on clients when the tower's spot arrives from the server.
 */
void AHighStrikerPawn::OnRep_TowerTransform()
{
	SetActorTransform(TowerTransform, false, nullptr, ETeleportType::TeleportPhysics);
}

/**
 * Sets the camera this player looks through.
 * @param InViewCamera The camera, or nothing to look through the pawn's own camera
 */
void AHighStrikerPawn::SetViewCamera(AActor* InViewCamera)
{
	ViewCamera = InViewCamera;

	// OnRep only runs on clients, so the host's own player is handled here.
	ApplyViewCamera();
}

/**
 * Points the player's view at the shared camera again, because starting to control a pawn resets the view.
 */
void AHighStrikerPawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	ApplyViewCamera();
}

/**
 * Called on clients when the camera to look through arrives from the server.
 */
void AHighStrikerPawn::OnRep_ViewCamera()
{
	ApplyViewCamera();
}

/**
 * Makes the local player look through ViewCamera, if this is their pawn.
 */
void AHighStrikerPawn::ApplyViewCamera()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!ViewCamera || !PlayerController || !PlayerController->IsLocalController())
	{
		return;
	}

	PlayerController->SetViewTargetWithBlend(ViewCamera, 0.f);
}

/**
 * Binds the press action. Called on the player's machine when they start controlling this pawn.
 * @param PlayerInputComponent The component that receives this player's input
 */
void AHighStrikerPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput || !PressAction)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("High Striker: %s has no press action set, so presses won't work."),
			*GetName()
		);

		return;
	}

	// Started fires once when the key goes down, so holding it doesn't count as more presses.
	EnhancedInput->BindAction(PressAction, ETriggerEvent::Started, this, &AHighStrikerPawn::Press);
}

/**
 * Adds or removes the input mapping and the HUD when control of this pawn changes,
 * for example when the player enters the minigame or goes back to the board.
 */
void AHighStrikerPawn::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	RemoveInputMapping();
	HideHud();

	AddInputMapping();
	ShowHud();
}

/**
 * Removes the input mapping and the HUD when the pawn is destroyed.
 */
void AHighStrikerPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveInputMapping();
	HideHud();
	Super::EndPlay(EndPlayReason);
}

/**
 * Shows the HUD if a local player controls this pawn.
 */
void AHighStrikerPawn::ShowHud()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !PlayerController->IsLocalController() || !HudClass || Hud)
	{
		return;
	}

	Hud = CreateWidget<UHighStrikerHudWidget>(PlayerController, HudClass);
	if (!Hud)
	{
		return;
	}

	Hud->SetPawn(this);

	// 150 is the team's layer for minigame screens: above the board HUD, below match results.
	Hud->AddToViewport(150);
}

/**
 * Removes the HUD from the screen.
 */
void AHighStrikerPawn::HideHud()
{
	if (Hud)
	{
		Hud->RemoveFromParent();
		Hud = nullptr;
	}
}

/**
 * Called every time the player presses Space or left mouse.
 */
void AHighStrikerPawn::Press()
{
	ServerPress();
}

/**
 * Runs on the server when the player presses. Checks for spam, then lets the minigame count it.
 */
void AHighStrikerPawn::ServerPress_Implementation()   
{
	if (!RecordPressIfAllowed())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("High Striker: %s is pressing faster than %d per second, press ignored."),
			*GetName(),
			MaxPressesPerSecond
		);

		return;
	}

	if (AHighStrikerMinigame* CurrentMinigame = Minigame.Get())
	{
		CurrentMinigame->RegisterPress(this);
	}
}

/**
 * Remembers the press unless the player has pressed too often in the last second.
 * @return True if the press is allowed
 */
bool AHighStrikerPawn::RecordPressIfAllowed()   
{
	const double Now = GetWorld()->GetTimeSeconds();

	// Forget presses older than one second.
	RecentPressTimes.RemoveAll([Now](const double PressTime)
	{
		return Now - PressTime > 1.0;
	});

	if (RecentPressTimes.Num() >= MaxPressesPerSecond)
	{
		return false;
	}

	RecentPressTimes.Add(Now);
	return true;
}

/**
 * Connects the pawn to the minigame, so its presses count.
 * @param InMinigame The minigame this pawn plays in
 * @param InTargetPresses How many presses it takes to win
 */
void AHighStrikerPawn::SetMinigame(AHighStrikerMinigame* InMinigame, int32 InTargetPresses)   
{
	Minigame = InMinigame;
	TargetPresses = InTargetPresses;
	PressCount = 0;
	RecentPressTimes.Reset();
	LaunchStartTime = -1.0;
}

/**
 * Remembers where the ball starts, so the launch can move it from there.
 */
void AHighStrikerPawn::BeginPlay()
{
	Super::BeginPlay();

	BallStartZ = BallMesh->GetRelativeLocation().Z;
}

/**
 * Launches the ball up the tower, as high as the player's progress, on every machine.
 */
void AHighStrikerPawn::Launch()
{
	LaunchStartTime = GetServerTime();

	// OnRep only runs on clients, so the server starts its own animation here.
	StartLaunchAnimation();
}

/**
 * Called on clients when the launch time arrives from the server.
 */
void AHighStrikerPawn::OnRep_LaunchStartTime()
{
	StartLaunchAnimation();
}

/**
 * Starts moving the ball on this machine.
 */
void AHighStrikerPawn::StartLaunchAnimation()
{
	if (LaunchStartTime >= 0.0)
	{
		SetActorTickEnabled(true);
	}
}

/**
 * Moves the ball during the launch. Only ticks while the ball is flying.
 */
void AHighStrikerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// How far through the launch we are, from 0 to 1. Uses the server's clock, so every machine shows the same moment.
	const double Elapsed = GetServerTime() - LaunchStartTime;
	const float Alpha = FMath::Clamp(static_cast<float>(Elapsed / LaunchDuration), 0.f, 1.f);

	// Fast at first and slowing down near the top, like a real high striker.
	const float Eased = FMath::InterpEaseOut(0.f, 1.f, Alpha, 3.f);

	// The winner's ball stops just under the bell. Everyone else's stops at their share of the way up.
	const float TopZ = BellMesh->GetRelativeLocation().Z - BellGap;
	const float TargetZ = FMath::Lerp(BallStartZ, TopZ, GetProgress());

	FVector BallLocation = BallMesh->GetRelativeLocation();
	BallLocation.Z = FMath::Lerp(BallStartZ, TargetZ, Eased);
	BallMesh->SetRelativeLocation(BallLocation);

	if (Alpha >= 1.f)
	{
		SetActorTickEnabled(false);
	}
}

/**
 * @return The server's clock, which is the same on every machine
 */
double AHighStrikerPawn::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	if (GameState)
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World ? World->GetTimeSeconds() : 0.0;
}

/**
 * Sets how many presses this player has made.
 * @param NewPressCount The new number of presses
 */
void AHighStrikerPawn::SetPressCount(int32 NewPressCount)   
{
	PressCount = NewPressCount;
}

/**
 * @return How far the player is, from 0 to 1
 */
float AHighStrikerPawn::GetProgress() const   
{
	if (TargetPresses <= 0)
	{
		return 0.f;
	}

	return FMath::Clamp(static_cast<float>(PressCount) / TargetPresses, 0.f, 1.f);
}

/**
 * Called on clients when a new press count arrives from the server.
 */
void AHighStrikerPawn::OnRep_PressCount()   
{
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: Client sees %s at %d/%d."),
		*GetName(),
		PressCount,
		TargetPresses
	);
}

/**
 * Adds the input mapping if a local player controls this pawn.
 */
void AHighStrikerPawn::AddInputMapping()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !PlayerController->IsLocalController() || !InputMapping)
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* InputSubsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer());

	if (!InputSubsystem)
	{
		return;
	}

	InputSubsystem->AddMappingContext(InputMapping, InputMappingPriority);
	MappedController = PlayerController;
}

/**
 * Removes the input mapping from the player it was added to.
 */
void AHighStrikerPawn::RemoveInputMapping()
{
	APlayerController* PlayerController = MappedController.Get();
	MappedController.Reset();

	if (!PlayerController || !InputMapping)
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
	{
		InputSubsystem->RemoveMappingContext(InputMapping);
	}
}