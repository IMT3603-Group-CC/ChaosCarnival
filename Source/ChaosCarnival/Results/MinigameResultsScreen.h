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
	/** Builds the Slate results panel in the supplied standings order, highlighting each first-place row. */
	virtual TSharedRef<SWidget> RebuildWidget() override;
};
