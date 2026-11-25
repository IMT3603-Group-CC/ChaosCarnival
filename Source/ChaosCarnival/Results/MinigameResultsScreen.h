#pragma once

#include "Blueprint/UserWidget.h"
#include "Minigames/MinigameTypes.h"
#include "MinigameResultsScreen.generated.h"

UCLASS()
class UMinigameResultsScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	FText Title;
	TArray<FMinigameStanding> Standings;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
};
