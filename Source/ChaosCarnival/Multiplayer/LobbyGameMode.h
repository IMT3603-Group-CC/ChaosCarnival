#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LobbyGameMode.generated.h"

/**
 * The lobby of a LAN game: players wait here until the host starts the game.
 *
 * Up to four players can join. When the host starts, everyone travels to the board together (seamless travel),
 * keeping their names, and the board's GameMode takes over as if they had joined it directly.
 * Use it as the GameMode Override of the lobby level (L_Lobby).
 */
UCLASS()
class CHAOSCARNIVAL_API ALobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALobbyGameMode();

	/** The fewest players a game can start with. */
	static constexpr int32 MinPlayers = 2;

	/** Turns away players once the lobby is full or the game has started. */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

	/** Gives the new player the name they typed on the LAN screen. */
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;

	/** Marks the host, and updates the player count other machines see. */
	virtual void PostLogin(APlayerController* NewPlayer) override;

	/** Updates the player count other machines see. */
	virtual void Logout(AController* Exiting) override;

	/** True if the game can start: between two and four players, and not already starting. */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	bool CanStartGame() const;

	/**
	 * Starts the game: hides it from other players' lists and takes everyone to the board.
	 *
	 * @return true if the game is starting
	 */
	UFUNCTION(BlueprintCallable, Category = "Lobby")
	bool StartGame();

private:
	/** Tells the LAN session how many players are in the lobby, for other players' lists. */
	void UpdateAdvertisedPlayerCount();

	bool bStarting = false;
};
