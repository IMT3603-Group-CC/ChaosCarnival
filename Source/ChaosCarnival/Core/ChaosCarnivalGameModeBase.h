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

	/**
	 * @brief Called on the server when a player joins. Gives them a default name.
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

protected:
	/** @brief Text before the player number in default names, e.g. "Player" gives "Player 1". */
	UPROPERTY(EditDefaultsOnly, Category="Players")
	FString PlayerNamePrefix = TEXT("Player");

private:
	/** @brief Number given to the next player who joins. Never reused, so names stay unique. */
	int32 NextPlayerNumber = 1;
};