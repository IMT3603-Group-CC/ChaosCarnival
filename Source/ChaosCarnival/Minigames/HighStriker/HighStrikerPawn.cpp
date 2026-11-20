#include "HighStrikerPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"

namespace HighStrikerPawnPrivate
{
	// The engine's basic shapes are 100 cm across with the pivot in the middle.
	constexpr float ShapeSize = 100.f;
	constexpr float TowerHeight = 400.f;
}

AHighStrikerPawn::AHighStrikerPawn()
{
	using namespace HighStrikerPawnPrivate;

	PrimaryActorTick.bCanEverTick = false;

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
 */
void AHighStrikerPawn::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	RemoveInputMapping();
	AddInputMapping();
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
 * Called every time the player presses Space or left mouse.
 */
void AHighStrikerPawn::Press()
{
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("High Striker: %s pressed on the %s."),
		*GetName(),
		HasAuthority() ? TEXT("server") : TEXT("client")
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