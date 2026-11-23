#include "LanSessionSubsystem.h"

#include "Multiplayer/UI/LanMenuWidget.h"
#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/OnlineSessionSubsystem.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "SocketSubsystem.h"
#include "TimerManager.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogLanSession, Log, All);

#define LOCTEXT_NAMESPACE "LanSessionSubsystem"

// Named, not anonymous, so these never clash with another file's helpers when files are compiled together.
namespace LanSessionPrivate
{
	/** The session settings other machines read when they find the game. */
	const FName HostNameKey(TEXT("HOST_NAME"));
	const FName PlayerCountKey(TEXT("PLAYER_COUNT"));

	/** Where the player's name is remembered, in GameUserSettings.ini. */
	const TCHAR* const ConfigSection = TEXT("/Script/ChaosCarnival.LanSessionSubsystem");
	const TCHAR* const PlayerNameConfigKey = TEXT("PlayerName");

	constexpr int32 MaxSearchResults = 20;

	/** Above the main menu, so the LAN screen shows on top of it. */
	constexpr int32 LanMenuZOrder = 10;

	/**
	 * Removes characters that would break a network address, and spaces at the ends.
	 *
	 * @param Name The name to clean up
	 */
	FString CleanName(const FString& Name)
	{
		FString Clean;
		for (const TCHAR Character : Name)
		{
			// '?', '=' and '#' separate the options in a network address.
			if (Character != TEXT('?') && Character != TEXT('=') && Character != TEXT('#') && !FChar::IsControl(Character))
			{
				Clean.AppendChar(Character);
			}
		}

		Clean.TrimStartAndEndInline();
		return Clean.Left(ULanSessionSubsystem::MaxNameLength);
	}

	ULanSessionSubsystem* FindSubsystem(const UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<ULanSessionSubsystem>() : nullptr;
	}

	// Console commands, to test LAN play without the screens.

	FAutoConsoleCommandWithWorldAndArgs NameCommand(
		TEXT("lan.name"),
		TEXT("lan.name <name>: sets the player's name."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULanSessionSubsystem* Lan = FindSubsystem(World))
			{
				Lan->SetPlayerName(FString::Join(Args, TEXT(" ")));
			}
		})
	);

	FAutoConsoleCommandWithWorldAndArgs HostCommand(
		TEXT("lan.host"),
		TEXT("lan.host: hosts a LAN game and opens the lobby."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULanSessionSubsystem* Lan = FindSubsystem(World))
			{
				Lan->HostGame();
			}
		})
	);

	FAutoConsoleCommandWithWorldAndArgs FindCommand(
		TEXT("lan.find"),
		TEXT("lan.find: looks for LAN games. The games found are written to the log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULanSessionSubsystem* Lan = FindSubsystem(World))
			{
				Lan->FindGames();
			}
		})
	);

	FAutoConsoleCommandWithWorldAndArgs JoinCommand(
		TEXT("lan.join"),
		TEXT("lan.join <number from lan.find, or the host's address>: joins a LAN game."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULanSessionSubsystem* Lan = FindSubsystem(World);
			if (!Lan || Args.IsEmpty())
			{
				return;
			}

			if (Args[0].IsNumeric() && !Args[0].Contains(TEXT(".")))
			{
				Lan->JoinGame(FCString::Atoi(*Args[0]));
			}
			else
			{
				Lan->JoinByAddress(Args[0]);
			}
		})
	);

	FAutoConsoleCommandWithWorldAndArgs StartCommand(
		TEXT("lan.start"),
		TEXT("lan.start: starts the game from the lobby. Host only."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ALobbyGameMode* Lobby = World ? World->GetAuthGameMode<ALobbyGameMode>() : nullptr)
			{
				Lobby->StartGame();
			}
		})
	);

	FAutoConsoleCommandWithWorldAndArgs LeaveCommand(
		TEXT("lan.leave"),
		TEXT("lan.leave: leaves the LAN game and goes back to the main menu."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULanSessionSubsystem* Lan = FindSubsystem(World))
			{
				Lan->LeaveGame();
			}
		})
	);
}

namespace LanPrivate = LanSessionPrivate;

/**
 * Listens for lost connections and failed travels, and loads the player's name.
 */
void ULanSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LoadPlayerName();

	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &ULanSessionSubsystem::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ULanSessionSubsystem::HandleTravelFailure);
	}

	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ULanSessionSubsystem::HandlePostLoadMap);
}

void ULanSessionSubsystem::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}

	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);

	if (const IOnlineSessionPtr Sessions = GetSessions())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionHandle);
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionHandle);
	}

	Super::Deinitialize();
}

/**
 * Hosts a LAN game: creates a session other machines can find, then opens the lobby as a listen server.
 */
void ULanSessionSubsystem::HostGame()
{
	if (bBusy)
	{
		return;
	}

	if (!GetSessions())
	{
		SetStatus(LOCTEXT("NoOnline", "LAN play is not available."));
		return;
	}

	bBusy = true;
	SetStatus(LOCTEXT("Hosting", "Starting a game..."));

	DestroySessionThen([this]()
	{
		CreateSession();
	});
}

void ULanSessionSubsystem::CreateSession()
{
	const IOnlineSessionPtr Sessions = GetSessions();
	if (!Sessions)
	{
		bBusy = false;
		return;
	}

	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = true;
	Settings.NumPublicConnections = MaxPlayers;
	Settings.NumPrivateConnections = 0;
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bUsesPresence = false;
	Settings.bAllowJoinViaPresence = false;
	Settings.bUseLobbiesIfAvailable = false;
	Settings.Set(LanPrivate::HostNameKey, PlayerName, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(LanPrivate::PlayerCountKey, 1, EOnlineDataAdvertisementType::ViaOnlineService);

	CreateSessionHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &ULanSessionSubsystem::HandleCreateSessionComplete)
	);

	if (!Sessions->CreateSession(0, NAME_GameSession, Settings))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionHandle);
		bBusy = false;
		SetStatus(LOCTEXT("HostFailed", "Could not start a game. Is the network on?"));
	}
}

void ULanSessionSubsystem::HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (const IOnlineSessionPtr Sessions = GetSessions())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionHandle);
	}

	bBusy = false;

	if (!bWasSuccessful)
	{
		SetStatus(LOCTEXT("HostFailed", "Could not start a game. Is the network on?"));
		return;
	}

	UE_LOG(LogLanSession, Log, TEXT("Hosting a LAN game as %s."), *PlayerName);
	OpenLobbyAsHost();
}

void ULanSessionSubsystem::OpenLobbyAsHost()
{
	// "listen" makes this machine the server that the other players connect to.
	UGameplayStatics::OpenLevelBySoftObjectPtr(
		GetGameInstance(),
		GetDefault<UChaosCarnivalSettings>()->LobbyMap,
		true,
		TEXT("listen") + GetNameOption()
	);
}

/**
 * Looks for LAN games on the network. OnGamesFound fires when done.
 */
void ULanSessionSubsystem::FindGames()
{
	if (bBusy)
	{
		return;
	}

	const IOnlineSessionPtr Sessions = GetSessions();
	if (!Sessions)
	{
		SetStatus(LOCTEXT("NoOnline", "LAN play is not available."));
		return;
	}

	bBusy = true;
	SetStatus(LOCTEXT("Searching", "Looking for games on your network..."));

	SessionSearch = MakeShared<FOnlineSessionSearch>();
	SessionSearch->bIsLanQuery = true;
	SessionSearch->MaxSearchResults = LanPrivate::MaxSearchResults;

	FindSessionsHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
		FOnFindSessionsCompleteDelegate::CreateUObject(this, &ULanSessionSubsystem::HandleFindSessionsComplete)
	);

	if (!Sessions->FindSessions(0, SessionSearch.ToSharedRef()))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsHandle);
		bBusy = false;
		SetStatus(LOCTEXT("SearchFailed", "Could not search the network. Is it on?"));
		OnGamesFound.Broadcast(TArray<FLanGameInfo>());
	}
}

void ULanSessionSubsystem::HandleFindSessionsComplete(bool bWasSuccessful)
{
	if (const IOnlineSessionPtr Sessions = GetSessions())
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsHandle);
	}

	bBusy = false;
	FoundGames.Reset();

	if (bWasSuccessful && SessionSearch.IsValid())
	{
		for (int32 ResultIndex = 0; ResultIndex < SessionSearch->SearchResults.Num(); ++ResultIndex)
		{
			const FOnlineSessionSearchResult& Result = SessionSearch->SearchResults[ResultIndex];
			const FOnlineSessionSettings& Settings = Result.Session.SessionSettings;

			FLanGameInfo& Game = FoundGames.AddDefaulted_GetRef();
			Game.Index = ResultIndex;
			Game.MaxPlayers = Settings.NumPublicConnections;
			Game.PingMs = Result.PingInMs;

			if (!Settings.Get(LanPrivate::HostNameKey, Game.HostName) || Game.HostName.IsEmpty())
			{
				Game.HostName = Result.Session.OwningUserName;
			}

			// Counted by the session itself, unless the host sent its own count.
			if (!Settings.Get(LanPrivate::PlayerCountKey, Game.Players))
			{
				Game.Players = Settings.NumPublicConnections - Result.Session.NumOpenPublicConnections;
			}

			UE_LOG(LogLanSession, Log, TEXT("Found LAN game %d: %s's game, %d/%d players, %d ms."),
				Game.Index, *Game.HostName, Game.Players, Game.MaxPlayers, Game.PingMs);
		}
	}

	if (!bWasSuccessful)
	{
		SetStatus(LOCTEXT("SearchFailed", "Could not search the network. Is it on?"));
	}
	else if (FoundGames.IsEmpty())
	{
		SetStatus(LOCTEXT("NoGames", "No games found. Ask the host for their address and join by address below."));
	}
	else
	{
		SetStatus(FText::Format(LOCTEXT("FoundGames", "Found {0} {0}|plural(one=game,other=games)."), FoundGames.Num()));
	}

	OnGamesFound.Broadcast(FoundGames);
}

/**
 * Joins a game from the last search, then travels to its host.
 *
 * @param Index The game's Index from OnGamesFound
 */
void ULanSessionSubsystem::JoinGame(int32 Index)
{
	if (bBusy)
	{
		return;
	}

	if (!GetSessions() || !SessionSearch.IsValid() || !SessionSearch->SearchResults.IsValidIndex(Index))
	{
		SetStatus(LOCTEXT("GameGone", "That game is no longer there. Search again."));
		return;
	}

	bBusy = true;
	SetStatus(LOCTEXT("Joining", "Joining..."));

	// A copy, because destroying an old session first can take a moment.
	const FOnlineSessionSearchResult Result = SessionSearch->SearchResults[Index];

	DestroySessionThen([this, Result]()
	{
		const IOnlineSessionPtr Sessions = GetSessions();
		if (!Sessions)
		{
			bBusy = false;
			return;
		}

		JoinSessionHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
			FOnJoinSessionCompleteDelegate::CreateUObject(this, &ULanSessionSubsystem::HandleJoinSessionComplete)
		);

		if (!Sessions->JoinSession(0, NAME_GameSession, Result))
		{
			Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionHandle);
			bBusy = false;
			SetStatus(LOCTEXT("JoinFailed", "Could not join that game."));
		}
	});
}

void ULanSessionSubsystem::HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	const IOnlineSessionPtr Sessions = GetSessions();
	if (Sessions)
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionHandle);
	}

	bBusy = false;

	switch (Result)
	{
	case EOnJoinSessionCompleteResult::Success:
		break;
	case EOnJoinSessionCompleteResult::SessionIsFull:
		SetStatus(LOCTEXT("GameFull", "That game is full."));
		return;
	case EOnJoinSessionCompleteResult::SessionDoesNotExist:
		SetStatus(LOCTEXT("GameGone", "That game is no longer there. Search again."));
		return;
	default:
		SetStatus(LOCTEXT("JoinFailed", "Could not join that game."));
		return;
	}

	FString Address;
	if (!Sessions || !Sessions->GetResolvedConnectString(NAME_GameSession, Address))
	{
		SetStatus(LOCTEXT("NoAddress", "Could not find the host's address."));
		return;
	}

	TravelToHost(Address);
}

/**
 * Joins a game by the host's address, without a session.
 *
 * @param Address The host's IP address, optionally with a port
 */
void ULanSessionSubsystem::JoinByAddress(const FString& Address)
{
	if (bBusy)
	{
		return;
	}

	const FString CleanAddress = Address.TrimStartAndEnd().Replace(TEXT(" "), TEXT(""));
	if (CleanAddress.IsEmpty())
	{
		SetStatus(LOCTEXT("NoAddressTyped", "Type the host's address first, for example 192.168.1.23."));
		return;
	}

	DestroySessionThen([this, CleanAddress]()
	{
		TravelToHost(CleanAddress);
	});
}

/**
 * Leaves the game or lobby and goes back to the main menu.
 */
void ULanSessionSubsystem::LeaveGame()
{
	LastError = FText::GetEmpty();
	bShowLanMenuOnMenuLoad = false;

	DestroySessionThen([this]()
	{
		UGameplayStatics::OpenLevelBySoftObjectPtr(GetGameInstance(), GetDefault<UChaosCarnivalSettings>()->MainMenuMap);
	});
}

void ULanSessionSubsystem::SetPlayerName(const FString& NewName)
{
	const FString Clean = LanPrivate::CleanName(NewName);
	if (Clean.IsEmpty() || Clean == PlayerName)
	{
		return;
	}

	PlayerName = Clean;

	if (GConfig)
	{
		GConfig->SetString(LanPrivate::ConfigSection, LanPrivate::PlayerNameConfigKey, *PlayerName, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

/**
 * Gets this machine's IPv4 addresses on the local network, without the loopback address.
 */
TArray<FString> ULanSessionSubsystem::GetLocalAddresses() const
{
	TArray<FString> Addresses;

	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	TArray<TSharedPtr<FInternetAddr>> AdapterAddresses;
	if (!Sockets || !Sockets->GetLocalAdapterAddresses(AdapterAddresses))
	{
		return Addresses;
	}

	for (const TSharedPtr<FInternetAddr>& AdapterAddress : AdapterAddresses)
	{
		if (!AdapterAddress.IsValid() || AdapterAddress->GetProtocolType() != FNetworkProtocolTypes::IPv4)
		{
			continue;
		}

		const FString Text = AdapterAddress->ToString(false);

		// Loopback only reaches this machine, and 169.254 means the network gave out no address.
		if (!Text.StartsWith(TEXT("127.")) && !Text.StartsWith(TEXT("169.254.")))
		{
			Addresses.AddUnique(Text);
		}
	}

	return Addresses;
}

FText ULanSessionSubsystem::ConsumeLastError()
{
	const FText Error = LastError;
	LastError = FText::GetEmpty();
	return Error;
}

/**
 * Shows the multiplayer screen with LAN games.
 */
void ULanSessionSubsystem::ShowLanMenu(APlayerController* PlayerController)
{
	if (UOnlineSessionSubsystem* Online = GetGameInstance()->GetSubsystem<UOnlineSessionSubsystem>())
	{
		Online->SetPrefersOnline(false);
	}

	ShowMultiplayerMenu(PlayerController);
}

/**
 * Shows the multiplayer screen on top of whatever is on screen, as it was last used.
 */
void ULanSessionSubsystem::ShowMultiplayerMenu(APlayerController* PlayerController)
{
	if (!PlayerController)
	{
		return;
	}

	const TSubclassOf<ULanMenuWidget> MenuClass = GetDefault<UChaosCarnivalSettings>()->LanMenuWidgetClass.LoadSynchronous();
	if (!MenuClass)
	{
		UE_LOG(LogLanSession, Error, TEXT("Set the LAN Menu Widget Class in Project Settings > Game > Chaos Carnival > Multiplayer."));
		return;
	}

	if (ULanMenuWidget* Menu = CreateWidget<ULanMenuWidget>(PlayerController, MenuClass))
	{
		Menu->AddToViewport(LanPrivate::LanMenuZOrder);
	}
}

/**
 * Hides the game from other players' lists and stops new players joining, once the game has started.
 */
void ULanSessionSubsystem::CloseToNewPlayers()
{
	if (UOnlineSessionSubsystem* Online = GetGameInstance()->GetSubsystem<UOnlineSessionSubsystem>())
	{
		Online->CloseToNewPlayers();
	}

	const IOnlineSessionPtr Sessions = GetSessions();
	FOnlineSessionSettings* Settings = Sessions ? Sessions->GetSessionSettings(NAME_GameSession) : nullptr;
	if (!Settings)
	{
		return;
	}

	Settings->bShouldAdvertise = false;
	Settings->bAllowJoinInProgress = false;
	Sessions->UpdateSession(NAME_GameSession, *Settings, true);
	Sessions->StartSession(NAME_GameSession);
}

void ULanSessionSubsystem::UpdateAdvertisedPlayerCount(int32 Players)
{
	if (UOnlineSessionSubsystem* Online = GetGameInstance()->GetSubsystem<UOnlineSessionSubsystem>())
	{
		Online->UpdateAdvertisedPlayerCount(Players);
	}

	const IOnlineSessionPtr Sessions = GetSessions();
	FOnlineSessionSettings* Settings = Sessions ? Sessions->GetSessionSettings(NAME_GameSession) : nullptr;
	if (!Settings)
	{
		return;
	}

	Settings->Set(LanPrivate::PlayerCountKey, Players, EOnlineDataAdvertisementType::ViaOnlineService);
	Sessions->UpdateSession(NAME_GameSession, *Settings, true);
}

IOnlineSessionPtr ULanSessionSubsystem::GetSessions() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GameInstance ? GameInstance->GetWorld() : nullptr);
	return OnlineSubsystem ? OnlineSubsystem->GetSessionInterface() : nullptr;
}

/**
 * Destroys the session this machine is in, if any, and ends any online game it hosts, then runs Next.
 *
 * @param Next What to do once the old session is gone
 */
void ULanSessionSubsystem::DestroySessionThen(TFunction<void()> Next)
{
	// An online game this machine hosts ends too: it is hosting, joining or leaving something else now.
	if (UOnlineSessionSubsystem* Online = GetGameInstance()->GetSubsystem<UOnlineSessionSubsystem>())
	{
		Online->EndHosting();
	}

	const IOnlineSessionPtr Sessions = GetSessions();
	if (!Sessions || !Sessions->GetNamedSession(NAME_GameSession))
	{
		Next();
		return;
	}

	TWeakObjectPtr<ULanSessionSubsystem> WeakThis(this);
	Sessions->DestroySession(
		NAME_GameSession,
		FOnDestroySessionCompleteDelegate::CreateLambda([WeakThis, Next](FName SessionName, bool bWasSuccessful)
		{
			if (WeakThis.IsValid())
			{
				Next();
			}
		})
	);
}

/**
 * Sends the player back to the main menu when the connection to the game is lost or joining fails.
 */
void ULanSessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	// Only the connection to the game matters, not other network drivers.
	if (NetDriver && NetDriver->NetDriverName != NAME_GameNetDriver)
	{
		return;
	}

	FText Reason;
	switch (FailureType)
	{
	case ENetworkFailure::ConnectionLost:
	case ENetworkFailure::ConnectionTimeout:
		Reason = LOCTEXT("ConnectionLost", "Lost the connection to the game. The host may have left.");
		break;
	case ENetworkFailure::NetDriverListenFailure:
		Reason = LOCTEXT("ListenFailed", "Could not host: the network port is busy. Close other copies of the game and try again.");
		break;
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
		Reason = LOCTEXT("Outdated", "The host has a different version of the game.");
		break;
	default:
		// Includes the reason the host gave, for example "The lobby is full."
		Reason = ErrorString.IsEmpty()
			? LOCTEXT("ConnectFailed", "Could not connect to the game.")
			: FText::FromString(ErrorString);
		break;
	}

	UE_LOG(LogLanSession, Warning, TEXT("Network failure (%s): %s"), ENetworkFailure::ToString(FailureType), *ErrorString);
	ReturnToMainMenu(Reason);
}

void ULanSessionSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	UE_LOG(LogLanSession, Warning, TEXT("Travel failure (%s): %s"), ETravelFailure::ToString(FailureType), *ErrorString);
	ReturnToMainMenu(LOCTEXT("TravelFailed", "Could not get to the game."));
}

/**
 * Ends the session and goes back to the main menu. Called after the engine has already decided to leave the game,
 * so this replaces where it goes: the main menu, instead of the game's default map.
 */
void ULanSessionSubsystem::ReturnToMainMenu(const FText& Reason)
{
	bBusy = false;
	LastError = Reason;
	bShowLanMenuOnMenuLoad = !Reason.IsEmpty();

	DestroySessionThen([this]()
	{
		UGameplayStatics::OpenLevelBySoftObjectPtr(GetGameInstance(), GetDefault<UChaosCarnivalSettings>()->MainMenuMap);
	});
}

/**
 * Opens the LAN screen when the main menu loads after something went wrong, so it can say what.
 */
void ULanSessionSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!bShowLanMenuOnMenuLoad || !LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	const FString MenuPackage = GetDefault<UChaosCarnivalSettings>()->MainMenuMap.GetLongPackageName();
	if (UWorld::RemovePIEPrefix(LoadedWorld->GetOutermost()->GetName()) != MenuPackage)
	{
		return;
	}

	bShowLanMenuOnMenuLoad = false;

	// A frame later, so the player controller exists and the main menu has added its own screen first.
	TWeakObjectPtr<UWorld> WeakWorld(LoadedWorld);
	LoadedWorld->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakWorld]()
	{
		if (WeakWorld.IsValid())
		{
			ShowMultiplayerMenu(WeakWorld->GetFirstPlayerController());
		}
	}));
}

void ULanSessionSubsystem::TravelToHost(const FString& Address)
{
	const UGameInstance* GameInstance = GetGameInstance();
	APlayerController* PlayerController = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
	if (!PlayerController)
	{
		bBusy = false;
		SetStatus(LOCTEXT("NoPlayer", "Could not join: no local player."));
		return;
	}

	UE_LOG(LogLanSession, Log, TEXT("Joining the LAN game at %s as %s."), *Address, *PlayerName);
	SetStatus(LOCTEXT("Connecting", "Connecting..."));
	PlayerController->ClientTravel(Address + GetNameOption(), TRAVEL_Absolute);
}

FString ULanSessionSubsystem::GetNameOption() const
{
	return FString::Printf(TEXT("?%s=%s"), PlayerNameOption, *PlayerName);
}

void ULanSessionSubsystem::SetStatus(const FText& Status)
{
	UE_LOG(LogLanSession, Log, TEXT("%s"), *Status.ToString());
	OnStatusChanged.Broadcast(Status);
}

/**
 * Loads the remembered name, or makes one from the computer's name the first time.
 */
void ULanSessionSubsystem::LoadPlayerName()
{
	FString SavedName;
	if (GConfig)
	{
		GConfig->GetString(LanPrivate::ConfigSection, LanPrivate::PlayerNameConfigKey, SavedName, GGameUserSettingsIni);
	}

	PlayerName = LanPrivate::CleanName(SavedName);
	if (PlayerName.IsEmpty())
	{
		PlayerName = LanPrivate::CleanName(FPlatformProcess::ComputerName());
	}

	if (PlayerName.IsEmpty())
	{
		PlayerName = TEXT("Player");
	}
}

#undef LOCTEXT_NAMESPACE
