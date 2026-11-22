#pragma once
#include "Core/ChaosCarnivalGameModeBase.h"
#include "SafeRaceGameMode.generated.h"

UCLASS()
class CHAOSCARNIVAL_API ASafeRaceGameMode : public AChaosCarnivalGameModeBase
{
	GENERATED_BODY()
public:
	ASafeRaceGameMode();
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& ID, FString& Error) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
};
