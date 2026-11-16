#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LobbyPlayerController.generated.h"

class ULobbyWidget;

/**
 * The player's controller in the lobby: shows the lobby screen on the player's own machine.
 */
UCLASS()
class CHAOSCARNIVAL_API ALobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/**
	 * Hides the lobby screen and gives the keyboard and mouse back to the game. Without this the board would
	 * ignore the game's input, because the lobby screen takes it all. Called before travelling to the board.
	 */
	void RestoreGameInput();

	/** Gives the input back to the game before this player's machine travels to the board. */
	virtual void PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel) override;

protected:
	/** Shows the lobby screen, with the mouse. */
	virtual void BeginPlay() override;

	/** Gives the input back to the game if the lobby closes some other way. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<ULobbyWidget> LobbyWidget;
};
