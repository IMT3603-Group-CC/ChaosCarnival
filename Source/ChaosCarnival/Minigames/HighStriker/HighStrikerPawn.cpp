#include "HighStrikerPawn.h"
#include "Audio/GameSounds.h"

#include "Minigames/HighStriker/HighStrikerMinigame.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/Level.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

#define LOCTEXT_NAMESPACE "HighStrikerPawn"

namespace HighStrikerPawnPrivate
{
	// The engine's basic shapes are 100 cm across with the pivot in the middle.
	constexpr float ShapeSize = 100.f;
	constexpr float TowerHeight = 400.f;

	// The ball counts as arrived once it is this close to its target height.
	constexpr float BallArriveDistance = 0.1f;

	// How many times per second the bell swings side to side while it wobbles.
	constexpr float BellWobblesPerSecond = 5.f;
}

AHighStrikerPawn::AHighStrikerPawn()
{
	using namespace HighStrikerPawnPrivate;

	// Ticks only while the ball is moving or the bell is wobbling. Turned on when the press count changes or the bell rings.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// Every player sees every tower, so the pawn and its position are sent to all machines.
	bReplicates = true;
	SetReplicatingMovement(true);

	// Sent to every machine at any distance. The server measures distance from the camera position a client last
	// reported, and clients only report it while their pawn moves. This pawn never moves, so for the server the client
	// is still on the board, far from the minigame level, and the other players' towers would never reach that client.
	bAlwaysRelevant = true;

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

	// Floats above the bell. Turned to face the front of the tower (the ball's side), where the camera looks from.
	// Text render components have no collision by default.
	NameLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("NameLabel"));
	NameLabel->SetupAttachment(Root);
	NameLabel->SetRelativeLocation(FVector(0.f, 0.f, TowerHeight + 90.f));
	NameLabel->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	NameLabel->SetHorizontalAlignment(EHTA_Center);

	// 40 cm tall letters, so the names can be read from the 4 player camera.
	NameLabel->SetWorldSize(40.f);

	// Empty until the player is known, instead of the engine's placeholder "Text".
	NameLabel->SetText(FText::GetEmpty());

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
	DOREPLIFETIME(AHighStrikerPawn, BellRingTime);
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
 * Sets the camera this player looks through, on every machine.
 * Nothing else is needed: CalcCamera reads ViewCamera every frame, here and on every client it is sent to.
 * @param InViewCamera The camera, or nothing to look through the pawn's own camera
 */
void AHighStrikerPawn::SetViewCamera(AActor* InViewCamera)
{
	ViewCamera = InViewCamera;
}

/**
 * Tells the player's camera where to look from: the shared camera while one is set, otherwise the tower's own camera.
 * The engine makes the controlled pawn the view target every time a player takes control of it, and would undo a
 * switch to the shared camera made during that. So the view target stays this pawn, and the pawn hands out the
 * shared camera's view instead. Runs every frame on each machine where this pawn is a player's view target.
 * @param DeltaTime Seconds since the last frame
 * @param OutResult The view to use: position, rotation, field of view and post process settings
 */
void AHighStrikerPawn::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	// IsValid, because the camera goes away with the minigame level when the players go back to the board.
	if (IsValid(ViewCamera))
	{
		ViewCamera->CalcCamera(DeltaTime, OutResult);
		return;
	}

	// No shared camera for this many players: look through the tower's own camera.
	Super::CalcCamera(DeltaTime, OutResult);
}

/**
 * Called on the server when a player takes control of this tower. Asks the minigame to line up the towers straight away.
 * On the board this happens behind the closed curtain, one player at a time, so the curtain opens on the final layout
 * and camera instead of cutting to them once the minigame starts.
 * @param NewController The controller that now controls this pawn
 */
void AHighStrikerPawn::PossessedBy(AController* NewController)
{
	// Sets the controller and the PlayerState first, which the minigame needs to find this player's tower.
	Super::PossessedBy(NewController);

	if (AHighStrikerMinigame* LevelMinigame = FindMinigameInLevel())
	{
		LevelMinigame->PlaceTowersBeforeStart();
	}
}

/**
 * @return The High Striker minigame in the level this pawn was spawned into, or nothing if there is none
 */
AHighStrikerMinigame* AHighStrikerPawn::FindMinigameInLevel() const
{
	// On the board the MinigameManager spawns this pawn into the minigame's level. When the level is opened on its own,
	// the GameMode spawns it into that same level. Either way, the minigame actor is in the pawn's level.
	const ULevel* Level = GetLevel();
	if (!Level)
	{
		return nullptr;
	}

	for (AActor* Actor : Level->Actors)
	{
		if (AHighStrikerMinigame* LevelMinigame = Cast<AHighStrikerMinigame>(Actor))
		{
			return LevelMinigame;
		}
	}

	return nullptr;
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
 * Adds or removes the input mapping when control of this pawn changes,
 * for example when the player enters the minigame or goes back to the board.
 * Also updates the name label, because whether this is the local player's tower may have changed.
 */
void AHighStrikerPawn::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	RemoveInputMapping();
	AddInputMapping();

	UpdateNameLabel();
}

/**
 * Updates the name label when the player's PlayerState arrives or changes.
 * On clients the PlayerState can arrive a moment after the pawn, so the name is filled in then.
 * @param NewPlayerState The PlayerState now on this pawn, or nothing
 * @param OldPlayerState The PlayerState that was on this pawn before, or nothing
 */
void AHighStrikerPawn::OnPlayerStateChanged(APlayerState* NewPlayerState, APlayerState* OldPlayerState)
{
	Super::OnPlayerStateChanged(NewPlayerState, OldPlayerState);

	UpdateNameLabel();
}

/**
 * Shows "YOU" above the tower on its own player's screen, and the player's name on everyone else's.
 */
void AHighStrikerPawn::UpdateNameLabel()
{
	// Only true on the machine of the player controlling this pawn, so "YOU" never shows on anyone else's screen.
	if (IsLocallyControlled())
	{
		NameLabel->SetText(LOCTEXT("YouLabel", "YOU"));
		NameLabel->SetTextRenderColor(OwnLabelColor);
		return;
	}

	// Empty until the PlayerState arrives, and again once the player has left the pawn.
	const APlayerState* State = GetPlayerState();
	NameLabel->SetText(State ? FText::FromString(State->GetPlayerName()) : FText::GetEmpty());
	NameLabel->SetTextRenderColor(OtherLabelColor);
}

/**
 * Removes the input mapping when the pawn is destroyed.
 */
void AHighStrikerPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveInputMapping();
	Super::EndPlay(EndPlayReason);
}

/**
 * Called every time the player presses Space or left mouse. Plays the thud right away on this
 * machine, then lets the server decide if the press counts.
 */
void AHighStrikerPawn::Press()
{
	if (HitSound)
	{
		// A small random pitch change, so fast mashing doesn't sound like a machine gun.
		UGameplayStatics::PlaySound2D(this, HitSound, 1.f, FMath::FRandRange(0.9f, 1.1f));
	}

	ServerPress();
}

/**
 * Plays the launch and bell sounds at this tower's bell.
 */
void AHighStrikerPawn::PlayBellSounds()
{
	const FVector BellLocation = BellMesh->GetComponentLocation();

	if (LaunchSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, BellLocation);
	}

	if (BellSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, BellSound, BellLocation);
	}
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
 * Connects the pawn to the minigame, so its presses count, and reads the player's name again for the label.
 * @param InMinigame The minigame this pawn plays in
 * @param InTargetPresses How many presses it takes to win
 */
void AHighStrikerPawn::ClientPlayCountdown_Implementation(double GoServerTime)
{
	UGameSounds::PlayCountdown(this, GoServerTime);
}

void AHighStrikerPawn::SetMinigame(AHighStrikerMinigame* InMinigame, int32 InTargetPresses)   
{
	Minigame = InMinigame;
	TargetPresses = InTargetPresses;
	PressCount = 0;
	RecentPressTimes.Reset();
	BellRingTime = -1.0;

	// The label shows the same name as the board HUD (the PlayerState's name), but only reads it when it changes hands.
	// When a GameMode spawns this pawn as a player joins, it is possessed before AChaosCarnivalGameModeBase::PostLogin
	// renames the player to "Player N", so the label still has the computer's name. By now every name is final.
	// Clients only ever receive the final name, so only the server's labels can be out of date.
	UpdateNameLabel();
}

/**
 * Remembers where the ball starts and how the bell rests, so Tick can move them from there.
 */
void AHighStrikerPawn::BeginPlay()
{
	Super::BeginPlay();

	BallStartZ = BallMesh->GetRelativeLocation().Z;
	BellRestRotation = BellMesh->GetRelativeRotation();
}

/**
 * Makes the bell wobble on every machine. Called for the player who reached the target.
 */
void AHighStrikerPawn::RingBell()
{
	// Every machine plays the wobble from this moment on the server's clock, so they all show the same swing.
	BellRingTime = GetServerTime();

	// OnRep only runs on clients, so the server starts its own wobble here.
	SetActorTickEnabled(true);

	// Same reason: the host plays the sounds here, clients play them in OnRep_BellRingTime.
	PlayBellSounds();
}

/**
 * Called on clients when the time the bell rang arrives from the server. Starts the wobble and plays the sounds.
 */
void AHighStrikerPawn::OnRep_BellRingTime()
{
	if (BellRingTime >= 0.0)
	{
		SetActorTickEnabled(true);
		PlayBellSounds();
	}
}

/**
 * Moves the ball toward the player's progress and wobbles the bell.
 * Turns itself off once the ball has arrived and the bell is still. The next change turns it back on.
 * @param DeltaSeconds Seconds since the last frame
 */
void AHighStrikerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Both run every frame, so the winner's ball can still be rising while the bell starts to wobble.
	const bool bBallMoving = MoveBall(DeltaSeconds);
	const bool bBellWobbling = WobbleBell();

	if (!bBallMoving && !bBellWobbling)
	{
		SetActorTickEnabled(false);
	}
}

/**
 * Moves the ball a step toward the height that matches the player's progress.
 * @param DeltaSeconds Seconds since the last frame
 * @return True while the ball is still moving
 */
bool AHighStrikerPawn::MoveBall(float DeltaSeconds)
{
	using namespace HighStrikerPawnPrivate;

	// No presses keeps the ball at the bottom. Reaching the target puts it just under the bell.
	const float TopZ = BellMesh->GetRelativeLocation().Z - BellGap;
	const float TargetZ = FMath::Lerp(BallStartZ, TopZ, GetProgress());

	FVector BallLocation = BallMesh->GetRelativeLocation();

	// Covers part of the remaining distance each frame: quick when far behind, slowing down as it arrives.
	const float NewZ = FMath::FInterpTo(static_cast<float>(BallLocation.Z), TargetZ, DeltaSeconds, BallFollowSpeed);

	// Close enough counts as arrived. Otherwise the last tiny steps would keep Tick running for a long time.
	const bool bArrived = FMath::IsNearlyEqual(NewZ, TargetZ, BallArriveDistance);

	BallLocation.Z = bArrived ? TargetZ : NewZ;
	BallMesh->SetRelativeLocation(BallLocation);

	return !bArrived;
}

/**
 * Tips the bell to the angle for this moment of the wobble. Uses the server's clock, so every machine matches.
 * @return True while the bell is still wobbling
 */
bool AHighStrikerPawn::WobbleBell()
{
	using namespace HighStrikerPawnPrivate;

	// The bell hasn't rung.
	if (BellRingTime < 0.0)
	{
		return false;
	}

	// Seconds since the bell rang. A client's clock can be a moment behind, so it waits at 0 until it catches up.
	const float Elapsed = FMath::Clamp(static_cast<float>(GetServerTime() - BellRingTime), 0.f, BellWobbleDuration);

	// Swings side to side, and every swing is smaller than the last, so the bell is still at the end.
	const float Fade = 1.f - Elapsed / BellWobbleDuration;
	const float Angle = BellWobbleAngle * Fade * FMath::Sin(Elapsed * BellWobblesPerSecond * UE_TWO_PI);

	// Roll tips the bell left and right as seen from the front of the tower.
	BellMesh->SetRelativeRotation(BellRestRotation + FRotator(0.f, 0.f, Angle));

	return Elapsed < BellWobbleDuration;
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

	// OnRep only runs on clients, so the server starts moving its own copy of the ball here.
	SetActorTickEnabled(true);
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
 * Called on clients when a new press count arrives from the server. Starts moving the ball toward the new height.
 * No log here: it would print a line for every press of every player.
 */
void AHighStrikerPawn::OnRep_PressCount()
{
	SetActorTickEnabled(true);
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

#undef LOCTEXT_NAMESPACE