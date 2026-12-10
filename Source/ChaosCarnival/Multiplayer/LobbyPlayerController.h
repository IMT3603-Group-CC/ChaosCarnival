#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LobbyPlayerController.generated.h"

class ULobbyWidget;

/**
 * The player's controller in the lobby: shows the lobby screen and the lobby camera on the player's own machine,
 * and asks the server to change the player's character.
 */
UCLASS()
class CHAOSCARNIVAL_API ALobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Actor tag of the camera that shows the lobby's slabs. Put it on a CameraActor in the lobby level. */
	static const FName LobbyCameraTag;

	/**
	 * Asks the server to change this player's character to the next one nobody else has.
	 * @param Direction 1 for the next character, -1 for the previous one
	 */
	UFUNCTION(Server, Reliable)
	void ServerChangeCharacter(int32 Direction);

	/** Tells the server this player typed the secret code, which lets them pick the secret characters. */
	UFUNCTION(Server, Reliable)
	void ServerUnlockSecretCharacters();

	/**
	 * Hides the lobby screen and gives the keyboard and mouse back to the game. Without this the board would
	 * ignore the game's input, because the lobby screen takes it all. Called before travelling to the board.
	 */
	void RestoreGameInput();

	/** Gives the input back to the game before this player's machine travels to the board. */
	virtual void PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel) override;

protected:
	/** Shows the lobby camera and the lobby screen, with the mouse. */
	virtual void BeginPlay() override;

	/** Gives the input back to the game if the lobby closes some other way. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<ULobbyWidget> LobbyWidget;
};
