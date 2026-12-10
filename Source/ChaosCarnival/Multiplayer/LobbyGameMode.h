#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LobbyGameMode.generated.h"

class ALobbyPlayerState;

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

	/**
	 * Changes the player's character to the next one nobody else has, going forwards or backwards through the list.
	 * Skips the secret characters until the player has typed the secret code. Server only.
	 *
	 * @param Player The player changing character
	 * @param Direction 1 for the next character, -1 for the previous one
	 * @return true if the character changed; false if every other character is taken
	 */
	bool ChangeCharacter(ALobbyPlayerState* Player, int32 Direction);

	/**
	 * The player typed the secret code: lets them pick the secret characters, and changes their character to the first
	 * secret one nobody else has, so they see it worked. Server only.
	 *
	 * @param Player The player who typed the code
	 * @return true if their character changed to a secret one; false if every secret character is taken
	 */
	bool UnlockSecretCharacters(ALobbyPlayerState* Player);

	/**
	 * Steps through the characters from From, wrapping round at the ends, and returns the first one not in Taken.
	 *
	 * @param Taken The characters other players have
	 * @param From The character to start from, which is never returned itself; INDEX_NONE starts at an end
	 * @param Direction 1 to step forwards, -1 to step backwards
	 * @param Count How many characters there are
	 * @return The free character, or INDEX_NONE if every other character is taken
	 */
	static int32 FindFreeCharacter(const TArray<int32>& Taken, int32 From, int32 Direction, int32 Count);

private:
	friend class FLobbyCharacterTest;
	friend class FLobbySecretCharactersTest;

	/** Gives a player who joined the lowest free slab and a random character nobody else has, never a secret one. */
	void SeatPlayer(ALobbyPlayerState* Player);

	/**
	 * Collects the slabs and characters of every lobby player except one.
	 *
	 * @param Except The player to leave out, usually the one asking
	 */
	void GetTaken(const ALobbyPlayerState* Except, TArray<int32>& OutSlabs, TArray<int32>& OutCharacters) const;

	/** Tells the LAN session how many players are in the lobby, for other players' lists. */
	void UpdateAdvertisedPlayerCount();

	bool bStarting = false;
};
