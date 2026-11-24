#pragma once
#include "Core/ChaosCarnivalGameModeBase.h"
#include "SafeRaceGameMode.generated.h"

UCLASS()
class CHAOSCARNIVAL_API ASafeRaceGameMode : public AChaosCarnivalGameModeBase
{
	GENERATED_BODY()
public:
	/** Selects the station pawn and disables pausing for the standalone race. */
	ASafeRaceGameMode();
	/** Rejects connections when four players are present or a race has already left its waiting phase. */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& ID, FString& Error) override;
	/** Rechecks capacity before possession, sends late arrivals to spectate and assigns a character if needed. */
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
};
