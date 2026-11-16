#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "LobbyPlayerState.generated.h"

/**
 * A player in the lobby. Knows whether they are the host, so the lobby screen can show it.
 * Their name is carried over to the board when the game starts.
 */
UCLASS()
class CHAOSCARNIVAL_API ALobbyPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	/** True for the player hosting the game. */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	bool IsHost() const { return bIsHost; }

	/** Server only. */
	void SetIsHost(bool bNewIsHost);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(Replicated)
	bool bIsHost = false;
};
