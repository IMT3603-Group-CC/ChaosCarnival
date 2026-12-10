#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ChaosCarnivalGameModeBase.generated.h"

UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	AChaosCarnivalGameModeBase();

	/** @brief Name of the launch option that sets the player count, e.g. "?Players=3" or "-Players=3". */
	static const TCHAR* PlayersOptionKey;

	/** @brief Name of the launch option that sets how many rounds the match lasts, e.g. "?Rounds=15" or "-Rounds=15". */
	static const TCHAR* RoundsOptionKey;

	/**
	 * @brief Reads the player count and the round count from the launch options before any actor begins play.
	 * @param MapName The map being loaded.
	 * @param Options The URL options the map was opened with, e.g. "?listen?Players=3".
	 * @param ErrorMessage Set to reject the game; left empty here.
	 */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	/**
	 * @brief Gets the player count chosen in the player selection menu or on the command line.
	 * @return The requested player count, or INDEX_NONE if none was given.
	 */
	UFUNCTION(BlueprintPure, Category="Players")
	int32 GetRequestedPlayerCount() const { return RequestedPlayerCount; }

	/**
	 * @brief Gets how many rounds the host chose in the lobby, or that were given on the command line.
	 * @return The requested round count, or INDEX_NONE if none was given.
	 */
	UFUNCTION(BlueprintPure, Category="Turn")
	int32 GetRequestedRoundCount() const { return RequestedRoundCount; }

	/**
	 * @brief Turns away players once the game has as many players as it was started with, while the board waits for
	 * its players. They see the reason on their main menu. Once the first turn has started, anyone may join to watch.
	 * @param Options The joining player's URL options.
	 * @param Address The joining player's network address.
	 * @param UniqueId The joining player's online id.
	 * @param ErrorMessage Set to turn the player away.
	 */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

	/**
	 * @brief Called on the server when a player joins. Gives them a default name.
	 * Not called for players coming from the LAN lobby, who keep the name they chose there.
	 * @param NewPlayer The controller of the player who joined.
	 */
	virtual void PostLogin(APlayerController* NewPlayer) override;

	/**
	 * @brief Called on the server when a player leaves. Takes them out of the turn order and any minigame,
	 * so the game doesn't wait for them.
	 * @param Exiting The controller of the player who is leaving. Its PlayerState is still valid here.
	 */
	virtual void Logout(AController* Exiting) override;

	/**
	 * @brief Called when a new player is ready to start. Registers them with the TurnManager.
	 * A player who joins after the first turn has started only watches.
	 * @param NewPlayer The controller of the player who is starting.
	 */
	virtual void HandleStartingNewPlayer_Implementation(
		APlayerController* NewPlayer
	) override;

	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer,
		const FTransform& SpawnTransform) override;

protected:
	/** @brief Text before the player number in default names, e.g. "Player" gives "Player 1". */
	UPROPERTY(EditDefaultsOnly, Category="Players")
	FString PlayerNamePrefix = TEXT("Player");

private:
	bool HasRoomForBoardPawn(AController* Player) const;

	/** @brief The level's TurnManager, or null if the level has none. */
	class ATurnManager* FindTurnManager() const;

	/** @brief True once the TurnManager has started the first turn. Players joining after that only watch. */
	bool HasMatchStarted() const;

	/** @brief Player count from the launch options, or INDEX_NONE to keep the TurnManager's own value. */
	int32 RequestedPlayerCount = INDEX_NONE;

	/** @brief Round count from the launch options, or INDEX_NONE to keep the TurnManager's own value. */
	int32 RequestedRoundCount = INDEX_NONE;

	/** @brief Number given to the next player who joins. Never reused, so names stay unique. */
	int32 NextPlayerNumber = 1;
};
