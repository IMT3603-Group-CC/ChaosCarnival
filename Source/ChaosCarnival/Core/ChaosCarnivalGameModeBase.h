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

	/**
	 * @brief Reads the player count from the launch options before any actor begins play.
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
	 * @brief Turns away players once the game has as many players as it was started with,
	 * e.g. someone trying to join a LAN game by address after it has started. They see the reason on their main menu.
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
	 * @brief Called when a new player is ready to start. Registers them with the TurnManager.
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

	/** @brief Player count from the launch options, or INDEX_NONE to keep the TurnManager's own value. */
	int32 RequestedPlayerCount = INDEX_NONE;

	/** @brief Number given to the next player who joins. Never reused, so names stay unique. */
	int32 NextPlayerNumber = 1;
};
