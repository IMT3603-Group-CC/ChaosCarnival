#include "RollercoasterPlayerComponent.h"

#include "Microphone/MicLoudnessComponent.h"
#include "Minigames/Rollercoaster/RollercoasterMinigame.h"
#include "Minigames/Rollercoaster/RollercoasterWidget.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
	// How often the player's loudness is sent to the server.
	constexpr float ReportInterval = 0.1f;

	// Above the HUD (0) and the slot machine prompt (100), below the match results screen (200).
	constexpr int32 ScreenZOrder = 150;
}

URollercoasterPlayerComponent::URollercoasterPlayerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

/**
 * Links the component to the minigame and the player it belongs to (server only).
 * @param InMinigame The minigame being played
 * @param InPlayer The player this component belongs to
 */
void URollercoasterPlayerComponent::Init(ARollercoasterMinigame* InMinigame, AChaosCarnivalPlayerState* InPlayer)
{
	Minigame = InMinigame;
	Player = InPlayer;
}

/**
 * Copies everyone's loudness and scores from the minigame (server only). It is then sent to the player's machine.
 */
void URollercoasterPlayerComponent::UpdateView()
{
	const ARollercoasterMinigame* CurrentMinigame = Minigame.Get();
	if (!CurrentMinigame)
	{
		return;
	}

	FRollercoasterView NewView;
	NewView.Cart = CurrentMinigame->GetCart();
	NewView.bFinished = !CurrentMinigame->IsRunning();

	for (const AChaosCarnivalPlayerState* Other : CurrentMinigame->GetPlayers())
	{
		FRollercoasterRow& Row = NewView.Rows.AddDefaulted_GetRef();
		Row.PlayerName = Other ? Other->GetPlayerName() : TEXT("Unknown");
		Row.Loudness = NewView.bFinished ? 0.f : CurrentMinigame->GetReportedLoudness(Other);
		Row.Score = CurrentMinigame->GetScore(Other);
		Row.bIsYou = Other == Player.Get();
	}

	View = NewView;
}

/**
 * @return This player's loudness straight from their mic, or 0 when not listening
 */
float URollercoasterPlayerComponent::GetLocalLoudness() const
{
	return Mic ? Mic->GetLoudness() : 0.f;
}

void URollercoasterPlayerComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocal())
	{
		return;
	}

	FreezeLocalPawn();
	StartListening();
	ShowScreen();
}

void URollercoasterPlayerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopListening();
	HideScreen();
	UnfreezeLocalPawn();

	Super::EndPlay(EndPlayReason);
}

void URollercoasterPlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Only the player it belongs to needs their view.
	DOREPLIFETIME_CONDITION(URollercoasterPlayerComponent, View, COND_OwnerOnly);
}

/**
 * Runs on the server: gives the loudness to the minigame, which checks it.
 */
void URollercoasterPlayerComponent::ServerReportLoudness_Implementation(float Loudness)
{
	if (ARollercoasterMinigame* CurrentMinigame = Minigame.Get())
	{
		CurrentMinigame->ReportLoudness(Player.Get(), Loudness);
	}
}

/**
 * Sends the current loudness to the server. Once the minigame is over, turns off the mic and lets the player walk.
 */
void URollercoasterPlayerComponent::SendLoudness()
{
	if (View.bFinished)
	{
		StopListening();
		UnfreezeLocalPawn();
		return;
	}

	ServerReportLoudness(GetLocalLoudness());
}

/**
 * Turns on the player's mic and starts sending their loudness.
 */
void URollercoasterPlayerComponent::StartListening()
{
	APlayerController* Controller = Cast<APlayerController>(GetOwner());
	if (!Controller)
	{
		return;
	}

	Mic = NewObject<UMicLoudnessComponent>(Controller);
	Mic->RegisterComponent();
	if (!Mic->StartCapture())
	{
		// Keep going: the player can still ride, and cc.Mic.FakeLoudness still works for testing.
		UE_LOG(LogTemp, Warning, TEXT("Scream Coaster: could not open the microphone. Screams won't count for this player."));
	}

	GetWorld()->GetTimerManager().SetTimer(ReportTimer, this, &URollercoasterPlayerComponent::SendLoudness, ReportInterval, true);
}

/**
 * Turns off the mic and stops sending.
 */
void URollercoasterPlayerComponent::StopListening()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReportTimer);
	}

	if (Mic)
	{
		Mic->DestroyComponent();
		Mic = nullptr;
	}
}

/**
 * Shows the loudness bars on the player's own machine.
 */
void URollercoasterPlayerComponent::ShowScreen()
{
	APlayerController* Controller = Cast<APlayerController>(GetOwner());
	if (!Controller)
	{
		return;
	}

	HideScreen();

	Widget = CreateWidget<URollercoasterWidget>(Controller, URollercoasterWidget::StaticClass());
	if (!Widget)
	{
		return;
	}

	Widget->SetComponent(this);
	Widget->AddToViewport(ScreenZOrder);
}

/**
 * Removes the loudness bars.
 */
void URollercoasterPlayerComponent::HideScreen()
{
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
}

/**
 * Stops the player's character walking and colliding on this machine. The server does the same, but the
 * player's own machine predicts its movement, so it has to be told too or it fights the seat.
 */
void URollercoasterPlayerComponent::FreezeLocalPawn()
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}

	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
	}

	Pawn->SetActorEnableCollision(false);
	FrozenPawn = Pawn;
}

/**
 * Lets the frozen character walk and collide again.
 */
void URollercoasterPlayerComponent::UnfreezeLocalPawn()
{
	APawn* Pawn = FrozenPawn.Get();
	FrozenPawn.Reset();
	if (!Pawn)
	{
		return;
	}

	Pawn->SetActorEnableCollision(true);

	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}
}

/**
 * @return true if the component is on the machine of the player it belongs to
 */
bool URollercoasterPlayerComponent::IsLocal() const
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	return Controller && Controller->IsLocalController();
}
