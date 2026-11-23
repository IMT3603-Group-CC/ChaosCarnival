#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "Multiplayer/LanSessionSubsystem.h"
#include "Multiplayer/RelayHostTunnel.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OnlineSessionSubsystem.generated.h"

class FJsonObject;
class ULanSessionSubsystem;

/**
 * Hosts, finds and joins games over the internet through the Chaos Carnival online server
 * (the ChaosCarnival-Server repository, run with Docker).
 *
 * The game still runs on the hosting player's machine as a listen server, the same as a LAN game. The online server
 * lists the games being hosted and relays their traffic, so players in different homes can play without opening
 * ports on their routers: the host keeps a tunnel open to the server (see FRelayHostTunnel), and the other players
 * connect to the server's game port for that session.
 *
 * Lobby, names, leaving and lost connections all work as in LAN games, through ULanSessionSubsystem; this subsystem
 * only adds the online server.
 *
 * The server's address is set in Project Settings > Game > Chaos Carnival > Multiplayer, or for one run with
 * -OnlineServer=host[:apiport] on the command line.
 *
 * Also adds console commands for testing: online.host, online.find and online.join.
 */
UCLASS()
class CHAOSCARNIVAL_API UOnlineSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Opens the relay tunnel when the lobby loads, and ends the online game if the player ends up in the main menu. */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * Shows the multiplayer screen with online games, for example from the main menu's Online button.
	 * The same screen as LAN games: Host, Refresh and the list use the online server.
	 */
	UFUNCTION(BlueprintCallable, Category = "Online")
	void ShowOnlineMenu(APlayerController* PlayerController);

	/** Hosts an online game: the server lists it, and the host goes to the lobby. */
	UFUNCTION(BlueprintCallable, Category = "Online")
	void HostGame();

	/** Asks the server for the games being hosted. OnGamesFound fires when done. */
	UFUNCTION(BlueprintCallable, Category = "Online")
	void FindGames();

	/**
	 * Joins a game from the last search.
	 *
	 * @param Index The game's Index from OnGamesFound
	 */
	UFUNCTION(BlueprintCallable, Category = "Online")
	void JoinGame(int32 Index);

	/** Gets the games found by the last search. */
	UFUNCTION(BlueprintPure, Category = "Online")
	const TArray<FLanGameInfo>& GetFoundGames() const { return FoundGames; }

	/** True while hosting, searching or joining. */
	UFUNCTION(BlueprintPure, Category = "Online")
	bool IsBusy() const { return bBusy; }

	/** True while this machine hosts an online game. */
	UFUNCTION(BlueprintPure, Category = "Online")
	bool IsHosting() const { return !SessionId.IsEmpty(); }

	/** Whether the LAN screen was last showing online games, so it opens the same way next time. */
	bool PrefersOnline() const { return bPrefersOnline; }
	void SetPrefersOnline(bool bOnline) { bPrefersOnline = bOnline; }

	/** Hides the game from other players' lists once it has started. Players already in keep playing. */
	void CloseToNewPlayers();

	/**
	 * Updates the number of players shown in other players' lists.
	 *
	 * @param Players How many players are in the lobby
	 */
	void UpdateAdvertisedPlayerCount(int32 Players);

	/** Takes the game off the server and closes the tunnel. Does nothing unless hosting. */
	void EndHosting();

	UPROPERTY(BlueprintAssignable, Category = "Online")
	FLanGamesFound OnGamesFound;

	UPROPERTY(BlueprintAssignable, Category = "Online")
	FLanStatusChanged OnStatusChanged;

private:
	/** The server's host name and API port, from the command line or the project settings. */
	void ReadServerAddress();

	FString GetApiUrl(const FString& Path) const;

	/** Makes a request to the server's API, with a JSON body if Body is set. */
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> MakeRequest(const FString& Verb, const FString& Path, const TSharedPtr<FJsonObject>& Body = nullptr) const;

	void SendSessionUpdate(const TSharedRef<FJsonObject>& Body);

	void HandleHostResponse(FHttpResponsePtr Response, bool bConnected);
	void HandleFindResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);

	/** Gives the tunnel the listen server's port once the lobby or board has loaded. */
	void HandlePostLoadMap(UWorld* LoadedWorld);

	/** Watches the tunnel from the game thread. */
	bool TickTunnel(float DeltaTime);

	/** Why a request failed, for the status line. */
	FText DescribeFailure(FHttpResponsePtr Response, bool bConnected) const;

	void SetStatus(const FText& Status);

	ULanSessionSubsystem* GetLan() const;

	/** This build's version. Only games of the same version are listed. */
	static FString GetGameVersion();

	FString ServerHost;
	int32 ApiPort = 8080;

	TArray<FLanGameInfo> FoundGames;

	/** The game port of each game found, by its place in FoundGames. */
	TArray<int32> FoundGamePorts;

	/** The game being hosted, empty if none. */
	FString SessionId;
	FString HostToken;

	TUniquePtr<FRelayHostTunnel> Tunnel;
	FTSTicker::FDelegateHandle TunnelTickHandle;
	FDelegateHandle PostLoadMapHandle;

	bool bWarnedNotRegistered = false;
	double HostStartTime = 0.0;

	bool bBusy = false;
	bool bPrefersOnline = false;
};
