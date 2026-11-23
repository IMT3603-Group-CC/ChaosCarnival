#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Engine/EngineBaseTypes.h"
#include "LanSessionSubsystem.generated.h"

class APlayerController;
class FOnlineSessionSearch;
class UNetDriver;

/**
 * A LAN game found on the network.
 */
USTRUCT(BlueprintType)
struct FLanGameInfo
{
	GENERATED_BODY()

	/** Its place in the last search. Pass it to JoinGame. */
	UPROPERTY(BlueprintReadOnly, Category = "LAN")
	int32 Index = INDEX_NONE;

	/** The name of the player hosting it. */
	UPROPERTY(BlueprintReadOnly, Category = "LAN")
	FString HostName;

	/** How many players are in its lobby. */
	UPROPERTY(BlueprintReadOnly, Category = "LAN")
	int32 Players = 0;

	UPROPERTY(BlueprintReadOnly, Category = "LAN")
	int32 MaxPlayers = 0;

	/** How long a message takes to get there and back, in milliseconds. */
	UPROPERTY(BlueprintReadOnly, Category = "LAN")
	int32 PingMs = 0;
};

/**
 * Fired when a search for LAN games has finished.
 *
 * @param Games The games found, empty if none
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLanGamesFound, const TArray<FLanGameInfo>&, Games);

/**
 * Fired when there is something to tell the player, for example "Searching..." or why joining failed.
 *
 * @param Status The message to show
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLanStatusChanged, const FText&, Status);

/**
 * Hosts, finds and joins games on the local network (LAN), with Unreal's Null online subsystem: no accounts needed.
 *
 * The host creates a LAN session, which other machines on the network can find, and opens the lobby as a listen server.
 * Players join from the list of games found, or by typing the host's address. When the host starts the game,
 * everyone travels from the lobby to the board together.
 *
 * If the connection is lost or joining fails, the player goes back to the main menu, where the LAN screen
 * opens and says what went wrong.
 *
 * Also adds console commands for testing: lan.name, lan.host, lan.find, lan.join, lan.start and lan.leave.
 */
UCLASS()
class CHAOSCARNIVAL_API ULanSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** The most players in a LAN game. The board has room for four. */
	static constexpr int32 MaxPlayers = 4;

	/** The longest name a player can have. The engine cuts player names at 20 characters. */
	static constexpr int32 MaxNameLength = 20;

	/**
	 * The travel option that carries the typed name, read by the lobby's GameMode.
	 * The engine fills "?Name=" with the network account's name when connecting, so the typed name needs its own option.
	 */
	static constexpr const TCHAR* PlayerNameOption = TEXT("PlayerName");

	/** Listens for lost connections and failed travels. */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Hosts a LAN game: other players can find it, and the host goes to the lobby. */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	void HostGame();

	/** Looks for LAN games on the network. OnGamesFound fires when done. */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	void FindGames();

	/**
	 * Joins a game from the last search.
	 *
	 * @param Index The game's Index from OnGamesFound
	 */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	void JoinGame(int32 Index);

	/**
	 * Joins a game by the host's address, for networks where games are not found by themselves.
	 *
	 * @param Address The host's IP address, for example "192.168.1.23", optionally with a port ("192.168.1.23:7777")
	 */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	void JoinByAddress(const FString& Address);

	/** Leaves the game or lobby and goes back to the main menu. If this is the host, the game ends for everyone. */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	void LeaveGame();

	/** Gets the player's name, shown in the lobby and on the board. */
	UFUNCTION(BlueprintPure, Category = "LAN")
	FString GetPlayerName() const { return PlayerName; }

	/**
	 * Sets and remembers the player's name. Characters that would break a network address are removed.
	 *
	 * @param NewName The name the player typed. An empty name keeps the old one.
	 */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	void SetPlayerName(const FString& NewName);

	/** Gets this machine's addresses on the local network, for other players to join by address. */
	UFUNCTION(BlueprintPure, Category = "LAN")
	TArray<FString> GetLocalAddresses() const;

	/** Gets why the player was last sent back to the main menu, and forgets it. Empty if nothing went wrong. */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	FText ConsumeLastError();

	/** Gets the games found by the last search. */
	UFUNCTION(BlueprintPure, Category = "LAN")
	const TArray<FLanGameInfo>& GetFoundGames() const { return FoundGames; }

	/** True while hosting, searching or joining. */
	UFUNCTION(BlueprintPure, Category = "LAN")
	bool IsBusy() const { return bBusy; }

	/** Shows the multiplayer screen with LAN games, for example from the main menu's Multiplayer button. */
	UFUNCTION(BlueprintCallable, Category = "LAN")
	void ShowLanMenu(APlayerController* PlayerController);

	/**
	 * Shows the multiplayer screen as it was last used, LAN or online. Use ShowLanMenu, or the online subsystem's
	 * ShowOnlineMenu, to choose.
	 */
	void ShowMultiplayerMenu(APlayerController* PlayerController);

	/** Hides the game from other players' lists and stops new players joining. Called by the lobby when the game starts. */
	void CloseToNewPlayers();

	/** Opens the lobby as a listen server, with this machine's player as the host. Used for LAN and online games. */
	void OpenLobbyAsHost();

	/**
	 * Ends the session and goes back to the main menu. The LAN screen opens there and shows Reason, if any.
	 *
	 * @param Reason Why the player was sent back; empty if nothing went wrong
	 */
	void ReturnToMainMenu(const FText& Reason);

	/**
	 * Updates the number of players shown in other players' lists. Host only.
	 *
	 * @param Players How many players are in the lobby
	 */
	void UpdateAdvertisedPlayerCount(int32 Players);

	UPROPERTY(BlueprintAssignable, Category = "LAN")
	FLanGamesFound OnGamesFound;

	UPROPERTY(BlueprintAssignable, Category = "LAN")
	FLanStatusChanged OnStatusChanged;

private:
	IOnlineSessionPtr GetSessions() const;

	/** Destroys the session this machine is in, if any, then runs Next. */
	void DestroySessionThen(TFunction<void()> Next);

	void CreateSession();
	void HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void HandleFindSessionsComplete(bool bWasSuccessful);
	void HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);

	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);

	/** Opens the LAN screen when the main menu loads after something went wrong. */
	void HandlePostLoadMap(UWorld* LoadedWorld);

	/** Travels this machine's player to a host. */
	void TravelToHost(const FString& Address);

	/** "?PlayerName=<player name>", added to every address this player travels to. */
	FString GetNameOption() const;

	void SetStatus(const FText& Status);

	/** Loads the remembered name, or makes one from the computer's name. */
	void LoadPlayerName();

	TSharedPtr<FOnlineSessionSearch> SessionSearch;
	TArray<FLanGameInfo> FoundGames;

	FDelegateHandle CreateSessionHandle;
	FDelegateHandle FindSessionsHandle;
	FDelegateHandle JoinSessionHandle;
	FDelegateHandle NetworkFailureHandle;
	FDelegateHandle TravelFailureHandle;
	FDelegateHandle PostLoadMapHandle;

	FString PlayerName;
	FText LastError;

	/** Set when the player is sent to the main menu with an error, so the LAN screen opens there. */
	bool bShowLanMenuOnMenuLoad = false;

	bool bBusy = false;
};
