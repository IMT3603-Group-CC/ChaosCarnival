#include "OnlineSessionSubsystem.h"

#include "Multiplayer/RelayHostTunnel.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GeneralProjectSettings.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "IPAddress.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogOnlineGame, Log, All);

#define LOCTEXT_NAMESPACE "OnlineSessionSubsystem"

// Named, not anonymous, so these never clash with another file's helpers when files are compiled together.
namespace OnlineSessionPrivate
{
	/** How long to wait for the online server before giving up. */
	constexpr float RequestTimeoutSeconds = 10.0f;

	/** How often the tunnel is checked on the game thread. */
	constexpr float TunnelCheckSeconds = 1.0f;

	/** If the relay has not answered the tunnel by then, its UDP ports are probably not reachable. */
	constexpr double RegisterWarningSeconds = 10.0;

	UOnlineSessionSubsystem* FindSubsystem(const UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UOnlineSessionSubsystem>() : nullptr;
	}

	// Console commands, to test online play without the screens. The server's address can be given with
	// -OnlineServer=host[:apiport] on the command line.

	FAutoConsoleCommandWithWorldAndArgs HostCommand(
		TEXT("online.host"),
		TEXT("online.host: hosts an online game through the online server and opens the lobby."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UOnlineSessionSubsystem* Online = FindSubsystem(World))
			{
				Online->HostGame();
			}
		})
	);

	FAutoConsoleCommandWithWorldAndArgs FindCommand(
		TEXT("online.find"),
		TEXT("online.find: lists the games on the online server. The games found are written to the log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UOnlineSessionSubsystem* Online = FindSubsystem(World))
			{
				Online->FindGames();
			}
		})
	);

	FAutoConsoleCommandWithWorldAndArgs JoinCommand(
		TEXT("online.join"),
		TEXT("online.join <number from online.find>: joins an online game."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UOnlineSessionSubsystem* Online = FindSubsystem(World);
			if (Online && !Args.IsEmpty() && Args[0].IsNumeric())
			{
				Online->JoinGame(FCString::Atoi(*Args[0]));
			}
		})
	);
}

namespace OnlinePrivate = OnlineSessionPrivate;

void UOnlineSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	// The LAN subsystem does the lobby, travel and failure handling for online games too.
	Collection.InitializeDependency<ULanSessionSubsystem>();

	Super::Initialize(Collection);

	ReadServerAddress();
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UOnlineSessionSubsystem::HandlePostLoadMap);
}

void UOnlineSessionSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	EndHosting();

	Super::Deinitialize();
}

void UOnlineSessionSubsystem::ShowOnlineMenu(APlayerController* PlayerController)
{
	bPrefersOnline = true;

	if (ULanSessionSubsystem* Lan = GetLan())
	{
		Lan->ShowMultiplayerMenu(PlayerController);
	}
}

/**
 * Hosts an online game: the server makes a session and opens a game port for it, this machine opens its tunnel to
 * the relay, then goes to the lobby as a listen server.
 */
void UOnlineSessionSubsystem::HostGame()
{
	ULanSessionSubsystem* Lan = GetLan();
	if (bBusy || !Lan || Lan->IsBusy())
	{
		return;
	}

	if (ServerHost.IsEmpty())
	{
		SetStatus(LOCTEXT("NoServer", "No online server is set. Set it in Project Settings > Chaos Carnival > Multiplayer."));
		return;
	}

	// A game this machine was already hosting is over.
	EndHosting();

	bBusy = true;
	SetStatus(LOCTEXT("Hosting", "Starting an online game..."));

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("name"), Lan->GetPlayerName());
	Body->SetStringField(TEXT("version"), GetGameVersion());
	Body->SetNumberField(TEXT("maxPlayers"), ULanSessionSubsystem::MaxPlayers);

	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = MakeRequest(TEXT("POST"), TEXT("/v1/sessions"), Body);
	Request->OnProcessRequestComplete().BindWeakLambda(this, [this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		HandleHostResponse(Response, bConnected);
	});
	Request->ProcessRequest();
}

void UOnlineSessionSubsystem::HandleHostResponse(FHttpResponsePtr Response, bool bConnected)
{
	bBusy = false;

	TSharedPtr<FJsonObject> Json;
	if (bConnected && Response.IsValid() && Response->GetResponseCode() == 201)
	{
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Json);
	}

	const TSharedPtr<FJsonObject>* Session = nullptr;
	FString NewSessionId;
	FString NewToken;
	int32 TunnelPort = 0;
	int32 GamePort = 0;

	const bool bValid = Json.IsValid()
		&& Json->TryGetObjectField(TEXT("session"), Session)
		&& (*Session)->TryGetStringField(TEXT("id"), NewSessionId)
		&& (*Session)->TryGetNumberField(TEXT("gamePort"), GamePort)
		&& Json->TryGetStringField(TEXT("hostToken"), NewToken)
		&& Json->TryGetNumberField(TEXT("tunnelPort"), TunnelPort);

	if (!bValid)
	{
		SetStatus(DescribeFailure(Response, bConnected));
		return;
	}

	SessionId = NewSessionId;
	HostToken = NewToken;
	HostStartTime = FPlatformTime::Seconds();
	bWarnedNotRegistered = false;

	Tunnel = MakeUnique<FRelayHostTunnel>(ServerHost, TunnelPort, HostToken);
	if (!Tunnel->Start())
	{
		SetStatus(LOCTEXT("TunnelFailed", "Could not connect to the online server's relay."));
		EndHosting();
		return;
	}

	TunnelTickHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UOnlineSessionSubsystem::TickTunnel),
		OnlinePrivate::TunnelCheckSeconds
	);

	UE_LOG(LogOnlineGame, Log, TEXT("Hosting online game %s; players join at %s:%d."), *SessionId, *ServerHost, GamePort);

	if (ULanSessionSubsystem* Lan = GetLan())
	{
		Lan->OpenLobbyAsHost();
	}
}

/**
 * Asks the server for the games being hosted with this version of the game.
 */
void UOnlineSessionSubsystem::FindGames()
{
	if (bBusy)
	{
		return;
	}

	if (ServerHost.IsEmpty())
	{
		SetStatus(LOCTEXT("NoServer", "No online server is set. Set it in Project Settings > Chaos Carnival > Multiplayer."));
		return;
	}

	bBusy = true;
	SetStatus(LOCTEXT("Searching", "Looking for online games..."));

	const FString Path = TEXT("/v1/sessions?version=") + FGenericPlatformHttp::UrlEncode(GetGameVersion());
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = MakeRequest(TEXT("GET"), Path);
	Request->OnProcessRequestComplete().BindWeakLambda(this, [this](FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
	{
		HandleFindResponse(Request, Response, bConnected);
	});
	Request->ProcessRequest();
}

void UOnlineSessionSubsystem::HandleFindResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
	bBusy = false;
	FoundGames.Reset();
	FoundGamePorts.Reset();

	TSharedPtr<FJsonObject> Json;
	const TArray<TSharedPtr<FJsonValue>>* Sessions = nullptr;
	const bool bValid = bConnected && Response.IsValid() && Response->GetResponseCode() == 200
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Json)
		&& Json.IsValid()
		&& Json->TryGetArrayField(TEXT("sessions"), Sessions);

	if (!bValid)
	{
		SetStatus(DescribeFailure(Response, bConnected));
		OnGamesFound.Broadcast(FoundGames);
		return;
	}

	// The time the request took is the best guess at the ping to the relay.
	const int32 PingMs = Request.IsValid() ? FMath::RoundToInt(Request->GetElapsedTime() * 1000.0f) : 0;

	for (const TSharedPtr<FJsonValue>& Value : *Sessions)
	{
		const TSharedPtr<FJsonObject>* Session = nullptr;
		int32 GamePort = 0;
		if (!Value.IsValid() || !Value->TryGetObject(Session) || !(*Session)->TryGetNumberField(TEXT("gamePort"), GamePort))
		{
			continue;
		}

		FLanGameInfo& Game = FoundGames.AddDefaulted_GetRef();
		Game.Index = FoundGames.Num() - 1;
		Game.HostName = (*Session)->GetStringField(TEXT("name"));
		Game.Players = (*Session)->GetIntegerField(TEXT("players"));
		Game.MaxPlayers = (*Session)->GetIntegerField(TEXT("maxPlayers"));
		Game.PingMs = PingMs;
		FoundGamePorts.Add(GamePort);

		UE_LOG(LogOnlineGame, Log, TEXT("Found online game %d: %s's game, %d/%d players, port %d."),
			Game.Index, *Game.HostName, Game.Players, Game.MaxPlayers, GamePort);
	}

	if (FoundGames.IsEmpty())
	{
		SetStatus(LOCTEXT("NoGames", "No online games right now. Host one!"));
	}
	else
	{
		SetStatus(FText::Format(LOCTEXT("FoundGames", "Found {0} online {0}|plural(one=game,other=games)."), FoundGames.Num()));
	}

	OnGamesFound.Broadcast(FoundGames);
}

/**
 * Joins a game from the last search by connecting to its game port on the server's relay.
 */
void UOnlineSessionSubsystem::JoinGame(int32 Index)
{
	ULanSessionSubsystem* Lan = GetLan();
	if (!Lan || bBusy)
	{
		return;
	}

	if (!FoundGamePorts.IsValidIndex(Index))
	{
		SetStatus(LOCTEXT("GameGone", "That game is no longer there. Search again."));
		return;
	}

	Lan->JoinByAddress(FString::Printf(TEXT("%s:%d"), *ServerHost, FoundGamePorts[Index]));
}

void UOnlineSessionSubsystem::CloseToNewPlayers()
{
	if (IsHosting())
	{
		const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
		Body->SetBoolField(TEXT("open"), false);
		SendSessionUpdate(Body);
	}
}

void UOnlineSessionSubsystem::UpdateAdvertisedPlayerCount(int32 Players)
{
	if (IsHosting())
	{
		const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
		Body->SetNumberField(TEXT("players"), Players);
		SendSessionUpdate(Body);
	}
}

void UOnlineSessionSubsystem::SendSessionUpdate(const TSharedRef<FJsonObject>& Body)
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = MakeRequest(TEXT("PATCH"), TEXT("/v1/sessions/") + SessionId, Body);
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + HostToken);
	Request->OnProcessRequestComplete().BindLambda([](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		if (!bConnected || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			UE_LOG(LogOnlineGame, Warning, TEXT("Could not update the online game's listing (%d)."),
				Response.IsValid() ? Response->GetResponseCode() : 0);
		}
	});
	Request->ProcessRequest();
}

/**
 * Takes the game off the server and closes the tunnel. The server would also notice by itself within half a minute.
 */
void UOnlineSessionSubsystem::EndHosting()
{
	if (TunnelTickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TunnelTickHandle);
		TunnelTickHandle.Reset();
	}

	if (Tunnel)
	{
		Tunnel->Shutdown();
		Tunnel.Reset();
	}

	if (SessionId.IsEmpty())
	{
		return;
	}

	UE_LOG(LogOnlineGame, Log, TEXT("Ending online game %s."), *SessionId);

	if (FModuleManager::Get().IsModuleLoaded(TEXT("HTTP")))
	{
		const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = MakeRequest(TEXT("DELETE"), TEXT("/v1/sessions/") + SessionId);
		Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + HostToken);
		Request->ProcessRequest();
	}

	SessionId.Reset();
	HostToken.Reset();
}

/**
 * Tells the tunnel which port the listen server is on once the lobby (or later the board) has loaded, and ends the
 * online game if the host is back in the main menu.
 */
void UOnlineSessionSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!IsHosting() || !LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	const FString MenuPackage = GetDefault<UChaosCarnivalSettings>()->MainMenuMap.GetLongPackageName();
	if (UWorld::RemovePIEPrefix(LoadedWorld->GetOutermost()->GetName()) == MenuPackage)
	{
		EndHosting();
		return;
	}

	UNetDriver* NetDriver = LoadedWorld->GetNetDriver();
	const TSharedPtr<const FInternetAddr> LocalAddress = NetDriver ? NetDriver->GetLocalAddr() : nullptr;
	if (Tunnel && LoadedWorld->GetNetMode() == NM_ListenServer && LocalAddress.IsValid())
	{
		UE_LOG(LogOnlineGame, Log, TEXT("Relaying players to the listen server on port %d."), LocalAddress->GetPort());
		Tunnel->SetListenPort(LocalAddress->GetPort());
	}
}

/**
 * Ends the game if the tunnel has stopped for good, and warns once if the relay has not answered.
 */
bool UOnlineSessionSubsystem::TickTunnel(float DeltaTime)
{
	if (!Tunnel)
	{
		return true;
	}

	if (Tunnel->HasFailed() || Tunnel->WasRejected())
	{
		const FText Reason = Tunnel->HasFailed()
			? LOCTEXT("RelayUnreachable", "Could not reach the online server.")
			: LOCTEXT("RelayEnded", "The online server ended the game.");

		// EndHosting removes this ticker, so stop it here as well.
		TunnelTickHandle.Reset();
		EndHosting();

		if (ULanSessionSubsystem* Lan = GetLan())
		{
			Lan->ReturnToMainMenu(Reason);
		}
		return false;
	}

	if (!Tunnel->IsRegistered() && !bWarnedNotRegistered && FPlatformTime::Seconds() - HostStartTime > OnlinePrivate::RegisterWarningSeconds)
	{
		bWarnedNotRegistered = true;
		UE_LOG(LogOnlineGame, Warning,
			TEXT("The online server's relay has not answered. Check that its UDP ports are open on the server's router and firewall."));
	}

	return true;
}

FText UOnlineSessionSubsystem::DescribeFailure(FHttpResponsePtr Response, bool bConnected) const
{
	if (!bConnected || !Response.IsValid())
	{
		return LOCTEXT("Unreachable", "Could not reach the online server. Check your internet connection.");
	}

	// The server says what went wrong, for example that it is hosting as many games as it can.
	TSharedPtr<FJsonObject> Json;
	FString Error;
	if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Json)
		&& Json.IsValid() && Json->TryGetStringField(TEXT("error"), Error))
	{
		UE_LOG(LogOnlineGame, Warning, TEXT("Online server: %d %s"), Response->GetResponseCode(), *Error);
		return FText::Format(LOCTEXT("ServerError", "Online server: {0}"), FText::FromString(Error));
	}

	UE_LOG(LogOnlineGame, Warning, TEXT("Online server answered %d."), Response->GetResponseCode());
	return LOCTEXT("BadResponse", "The online server gave an unexpected answer. Is it up to date?");
}

/**
 * Reads the server's address from -OnlineServer=host[:apiport], or from the project settings.
 */
void UOnlineSessionSubsystem::ReadServerAddress()
{
	const UChaosCarnivalSettings* Settings = GetDefault<UChaosCarnivalSettings>();
	FString Address = Settings->OnlineServerAddress;
	ApiPort = Settings->OnlineApiPort;

	FString CommandLineAddress;
	if (FParse::Value(FCommandLine::Get(), TEXT("OnlineServer="), CommandLineAddress))
	{
		Address = CommandLineAddress;
	}

	Address.TrimStartAndEndInline();
	Address.RemoveFromStart(TEXT("http://"));
	Address.RemoveFromEnd(TEXT("/"));

	FString Host;
	FString Port;
	if (Address.Split(TEXT(":"), &Host, &Port, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && Port.IsNumeric())
	{
		Address = Host;
		ApiPort = FCString::Atoi(*Port);
	}

	ServerHost = Address;
	UE_LOG(LogOnlineGame, Log, TEXT("Online server: %s"), ServerHost.IsEmpty() ? TEXT("(not set)") : *GetApiUrl(TEXT("")));
}

FString UOnlineSessionSubsystem::GetApiUrl(const FString& Path) const
{
	return FString::Printf(TEXT("http://%s:%d%s"), *ServerHost, ApiPort, *Path);
}

TSharedRef<IHttpRequest, ESPMode::ThreadSafe> UOnlineSessionSubsystem::MakeRequest(const FString& Verb, const FString& Path, const TSharedPtr<FJsonObject>& Body) const
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(Verb);
	Request->SetURL(GetApiUrl(Path));
	Request->SetTimeout(OnlinePrivate::RequestTimeoutSeconds);
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));

	if (Body.IsValid())
	{
		FString Content;
		FJsonSerializer::Serialize(Body.ToSharedRef(), TJsonWriterFactory<>::Create(&Content));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(Content);
	}

	return Request;
}

void UOnlineSessionSubsystem::SetStatus(const FText& Status)
{
	UE_LOG(LogOnlineGame, Log, TEXT("%s"), *Status.ToString());
	OnStatusChanged.Broadcast(Status);
}

ULanSessionSubsystem* UOnlineSessionSubsystem::GetLan() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<ULanSessionSubsystem>() : nullptr;
}

FString UOnlineSessionSubsystem::GetGameVersion()
{
	return GetDefault<UGeneralProjectSettings>()->ProjectVersion;
}

#undef LOCTEXT_NAMESPACE
