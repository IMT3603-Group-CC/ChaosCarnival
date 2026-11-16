#include "RockPaperScissorsPlayerComponent.h"

#include "Minigames/RockPaperScissors/RockPaperScissorsWidget.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

namespace
{
	// Above the HUD and the slot machine prompt (100), below the match results screen (200).
	constexpr int32 ScreenZOrder = 150;
}

URockPaperScissorsPlayerComponent::URockPaperScissorsPlayerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);

	WidgetClass = TSoftClassPtr<URockPaperScissorsWidget>(
		FSoftObjectPath(TEXT("/Game/Minigames/RockPaperScissors/WBP_RockPaperScissors.WBP_RockPaperScissors_C"))
	);
}

/**
 * Links the component to the minigame and the player it shows (server only).
 * @param InMinigame The minigame being played
 * @param InPlayer The player this component belongs to
 */
void URockPaperScissorsPlayerComponent::Init(ARockPaperScissorsMinigame* InMinigame, AChaosCarnivalPlayerState* InPlayer)
{
	Minigame = InMinigame;
	Player = InPlayer;
}

/**
 * Copies the player's current state from the minigame (server only). It is then sent to their machine.
 */
void URockPaperScissorsPlayerComponent::UpdateView()
{
	const ARockPaperScissorsMinigame* CurrentMinigame = Minigame.Get();
	const AChaosCarnivalPlayerState* CurrentPlayer = Player.Get();
	if (!CurrentMinigame || !CurrentPlayer)
	{
		return;
	}

	FRockPaperScissorsView NewView;
	NewView.BracketRound = CurrentMinigame->GetBracketRound();
	NewView.ThrowsToWin = CurrentMinigame->GetThrowsToWin();
	NewView.Placement = CurrentMinigame->GetPlacement(CurrentPlayer);
	NewView.bCanPick = CurrentMinigame->IsWaitingForChoice(CurrentPlayer);
	NewView.bShowingThrow = CurrentMinigame->IsShowingThrow();

	if (const AChaosCarnivalPlayerState* Opponent = CurrentMinigame->GetOpponent(CurrentPlayer))
	{
		NewView.OpponentName = Opponent->GetPlayerName();
	}

	CurrentMinigame->GetMatchScore(CurrentPlayer, NewView.Wins, NewView.OpponentWins);

	// Hidden (None) until everyone in the match has picked, so the opponent's pick can't be seen early.
	CurrentMinigame->GetLastThrow(CurrentPlayer, NewView.Choice, NewView.OpponentChoice);

	if (NewView.bCanPick)
	{
		NewView.PickEndTime = GetServerTime() + CurrentMinigame->GetPickTimeRemaining();
	}

	View = NewView;
}

/**
 * @return The seconds left to pick, or 0 when it isn't time to pick
 */
float URockPaperScissorsPlayerComponent::GetPickTimeRemaining() const
{
	if (!View.bCanPick)
	{
		return 0.f;
	}

	return FMath::Max(0.f, static_cast<float>(View.PickEndTime - GetServerTime()));
}

/**
 * Sends the player's pick to the server.
 * @param Choice Rock, paper or scissors
 */
void URockPaperScissorsPlayerComponent::SubmitChoice(ERockPaperScissorsChoice Choice)
{
	ServerSubmitChoice(Choice);
}

/**
 * Runs on the server: gives the pick to the minigame.
 */
void URockPaperScissorsPlayerComponent::ServerSubmitChoice_Implementation(ERockPaperScissorsChoice Choice)
{
	if (ARockPaperScissorsMinigame* CurrentMinigame = Minigame.Get())
	{
		CurrentMinigame->SubmitChoice(Player.Get(), Choice);
	}
}

void URockPaperScissorsPlayerComponent::BeginPlay()
{
	Super::BeginPlay();
	ShowScreen();
}

void URockPaperScissorsPlayerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideScreen();
	Super::EndPlay(EndPlayReason);
}

void URockPaperScissorsPlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Only the player it belongs to needs their view.
	DOREPLIFETIME_CONDITION(URockPaperScissorsPlayerComponent, View, COND_OwnerOnly);
}

/**
 * Shows the popup, if this is the player's own machine, and gives them a cursor to click with.
 */
void URockPaperScissorsPlayerComponent::ShowScreen()
{
	APlayerController* Controller = Cast<APlayerController>(GetOwner());
	if (!Controller || !Controller->IsLocalController())
	{
		return;
	}

	HideScreen();

	UClass* LoadedWidgetClass = WidgetClass.LoadSynchronous();
	if (!LoadedWidgetClass)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Rock Paper Scissors: popup widget %s not found. Create it as a Widget Blueprint with RockPaperScissorsWidget as its parent."),
			*WidgetClass.ToString()
		);

		return;
	}

	Widget = CreateWidget<URockPaperScissorsWidget>(Controller, LoadedWidgetClass);
	if (!Widget)
	{
		return;
	}

	Widget->SetComponent(this);
	Widget->AddToViewport(ScreenZOrder);

	bPrevShowMouseCursor = Controller->ShouldShowMouseCursor();
	Controller->SetShowMouseCursor(true);

	// Focus the popup so keys 1-3 reach it.
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Widget->TakeWidget());
	InputMode.SetHideCursorDuringCapture(false);
	Controller->SetInputMode(InputMode);
}

/**
 * Removes the popup and gives back normal game input.
 */
void URockPaperScissorsPlayerComponent::HideScreen()
{
	if (!Widget)
	{
		return;
	}

	Widget->RemoveFromParent();
	Widget = nullptr;

	if (APlayerController* Controller = Cast<APlayerController>(GetOwner()))
	{
		Controller->SetShowMouseCursor(bPrevShowMouseCursor);
		Controller->SetInputMode(FInputModeGameOnly());
	}
}

/**
 * @return The server's game time, which every machine knows
 */
double URockPaperScissorsPlayerComponent::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	if (GameState)
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World ? World->GetTimeSeconds() : 0.0;
}
