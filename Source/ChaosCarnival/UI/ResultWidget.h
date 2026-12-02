#pragma once

#include "Blueprint/UserWidget.h"
#include "ResultWidget.generated.h"

/** A local player's end-of-minigame panel showing every participant's place, name, and reward. */
UCLASS()
class CHAOSCARNIVAL_API UResultWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	/** Builds the panel before it is added to the screen. Lines arrive from the server in placement order. */
	void SetStandings(const TArray<FString>& Lines);
};
