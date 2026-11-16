#include "LobbyGameMode.h"

#include "Multiplayer/LanSessionSubsystem.h"
#include "Multiplayer/LobbyPlayerController.h"
#include "Multiplayer/LobbyPlayerState.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ALobbyGameMode::ALobbyGameMode()
{
	// Players keep their connection and name when the host takes everyone to the board.
	bUseSeamlessTravel = true;

	// Nobody walks around in the lobby: it is only a screen.
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ALobbyPlayerController::StaticClass();
	PlayerStateClass = ALobbyPlayerState::StaticClass();
}

/**
 * Turns away players once the lobby is full or the game has started. They see the reason on their main menu.
 */
void ALobbyGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);

	if (!ErrorMessage.IsEmpty())
	{
		return;
	}

	if (bStarting)
	{
		ErrorMessage = TEXT("The game has already started.");
	}
	else if (GetNumPlayers() >= ULanSessionSubsystem::MaxPlayers)
	{
		ErrorMessage = TEXT("The lobby is full.");
	}
}

/**
 * Gives the new player the name they typed on the LAN screen. It comes in its own option, because the engine
 * fills "?Name=" with the network account's name (the computer's name).
 */
FString ALobbyGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString ErrorMessage = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);

	const FString TypedName = UGameplayStatics::ParseOption(Options, ULanSessionSubsystem::PlayerNameOption)
		.TrimStartAndEnd()
		.Left(ULanSessionSubsystem::MaxNameLength);

	if (ErrorMessage.IsEmpty() && !TypedName.IsEmpty())
	{
		ChangeName(NewPlayerController, TypedName, false);
	}

	return ErrorMessage;
}

/**
 * Marks the host (the player on the machine running the lobby), and updates the player count other machines see.
 */
void ALobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (NewPlayer && NewPlayer->IsLocalController())
	{
		if (ALobbyPlayerState* LobbyPlayer = NewPlayer->GetPlayerState<ALobbyPlayerState>())
		{
			LobbyPlayer->SetIsHost(true);
		}
	}

	UpdateAdvertisedPlayerCount();
}

void ALobbyGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	// The leaving player is still counted during this call, so the count is updated on the next frame.
	GetWorldTimerManager().SetTimerForNextTick(this, &ALobbyGameMode::UpdateAdvertisedPlayerCount);
}

bool ALobbyGameMode::CanStartGame() const
{
	// The players in the lobby. GetNumPlayers would count the same, but cannot be used in a const function.
	const int32 Players = GameState ? GameState->PlayerArray.Num() : 0;
	return !bStarting && Players >= MinPlayers && Players <= ULanSessionSubsystem::MaxPlayers;
}

/**
 * Starts the game: hides it from other players' lists, then takes everyone to the board.
 * The board's TurnManager waits for exactly this many players.
 *
 * @return true if the game is starting
 */
bool ALobbyGameMode::StartGame()
{
	if (!CanStartGame())
	{
		return false;
	}

	const FString BoardPath = GetDefault<UChaosCarnivalSettings>()->BoardMap.GetLongPackageName();
	if (BoardPath.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("Lobby: set the Board Map in Project Settings > Game > Chaos Carnival > Multiplayer."));
		return false;
	}

	bStarting = true;

	if (ULanSessionSubsystem* Lan = GetGameInstance()->GetSubsystem<ULanSessionSubsystem>())
	{
		Lan->CloseToNewPlayers();
	}

	// The host's own player does not get a travel message like the others, so give its input back here.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ALobbyPlayerController* LobbyController = Cast<ALobbyPlayerController>(It->Get()))
		{
			LobbyController->RestoreGameInput();
		}
	}

	const FString TravelUrl = FString::Printf(TEXT("%s?listen?Players=%d"), *BoardPath, GetNumPlayers());
	UE_LOG(LogTemp, Log, TEXT("Lobby: starting the game with %d players (%s)."), GetNumPlayers(), *TravelUrl);

	GetWorld()->ServerTravel(TravelUrl);
	return true;
}

void ALobbyGameMode::UpdateAdvertisedPlayerCount()
{
	if (ULanSessionSubsystem* Lan = GetGameInstance()->GetSubsystem<ULanSessionSubsystem>())
	{
		Lan->UpdateAdvertisedPlayerCount(GetNumPlayers());
	}
}
