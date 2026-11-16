#include "LobbyPlayerController.h"

#include "Multiplayer/UI/LobbyWidget.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Blueprint/UserWidget.h"

/**
 * Shows the lobby screen on this player's machine, with the mouse.
 */
void ALobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	const TSubclassOf<ULobbyWidget> WidgetClass = GetDefault<UChaosCarnivalSettings>()->LobbyWidgetClass.LoadSynchronous();
	if (!WidgetClass)
	{
		UE_LOG(LogTemp, Error, TEXT("Lobby: set the Lobby Widget Class in Project Settings > Game > Chaos Carnival > Multiplayer."));
		return;
	}

	LobbyWidget = CreateWidget<ULobbyWidget>(this, WidgetClass);
	if (!LobbyWidget)
	{
		return;
	}

	LobbyWidget->AddToViewport();

	FInputModeUIOnly LobbyInputMode;
	LobbyInputMode.SetWidgetToFocus(LobbyWidget->TakeWidget());
	SetInputMode(LobbyInputMode);
	SetShowMouseCursor(true);
}

void ALobbyPlayerController::RestoreGameInput()
{
	if (!IsLocalController())
	{
		return;
	}

	if (LobbyWidget)
	{
		LobbyWidget->RemoveFromParent();
		LobbyWidget = nullptr;
	}

	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
}

void ALobbyPlayerController::PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel)
{
	RestoreGameInput();

	Super::PreClientTravel(PendingURL, TravelType, bIsSeamlessTravel);
}

void ALobbyPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreGameInput();

	Super::EndPlay(EndPlayReason);
}
