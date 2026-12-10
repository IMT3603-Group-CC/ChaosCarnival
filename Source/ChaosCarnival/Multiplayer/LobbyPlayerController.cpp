#include "LobbyPlayerController.h"

#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/LobbyPlayerState.h"
#include "Multiplayer/UI/LobbyWidget.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

const FName ALobbyPlayerController::LobbyCameraTag = TEXT("LobbyCamera");

void ALobbyPlayerController::ServerChangeCharacter_Implementation(int32 Direction)
{
	if (ALobbyGameMode* Lobby = GetWorld()->GetAuthGameMode<ALobbyGameMode>())
	{
		Lobby->ChangeCharacter(GetPlayerState<ALobbyPlayerState>(), Direction);
	}
}

void ALobbyPlayerController::ServerUnlockSecretCharacters_Implementation()
{
	if (ALobbyGameMode* Lobby = GetWorld()->GetAuthGameMode<ALobbyGameMode>())
	{
		Lobby->UnlockSecretCharacters(GetPlayerState<ALobbyPlayerState>());
	}
}

/**
 * Shows the lobby camera and the lobby screen on this player's machine, with the mouse.
 */
void ALobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	// Nobody has a pawn in the lobby, so look through the lobby's camera at the slabs.
	TArray<AActor*> Cameras;
	UGameplayStatics::GetAllActorsOfClassWithTag(this, ACameraActor::StaticClass(), LobbyCameraTag, Cameras);
	if (Cameras.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("Lobby: no CameraActor tagged %s in the lobby level."), *LobbyCameraTag.ToString());
	}
	else
	{
		SetViewTarget(Cameras[0]);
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
