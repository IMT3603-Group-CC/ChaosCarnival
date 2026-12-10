#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "LobbyGameState.generated.h"

/**
 * What everyone in the LAN lobby can see about the game the host is setting up: for now, how many rounds it lasts.
 * The lobby's GameMode (ALobbyGameMode) changes it, on the host's machine, and it replicates to the others.
 */
UCLASS()
class CHAOSCARNIVAL_API ALobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	/** How many rounds the game lasts: 10, 15 or 20 (see ALobbyGameMode::GetRoundChoices). */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	int32 GetRoundCount() const { return RoundCount; }

	/** Server only: changes the number of rounds. ALobbyGameMode::ChangeRoundCount calls this. */
	void SetRoundCount(int32 NewRoundCount);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(Replicated)
	int32 RoundCount = 10;
};
