#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "SwapPlayerWidget.generated.h"

class AChaosCarnivalPlayerController;

UCLASS()
class CHAOSCARNIVAL_API USwapPlayerButton : public UButton
{
	GENERATED_BODY()

public:
	void Configure(AChaosCarnivalPlayerController& Chooser, int32 TargetIndex, int32 OfferedRound);

private:
	FSimpleDelegate SubmitChoice;

	UFUNCTION()
	void Choose();
};

UCLASS()
class CHAOSCARNIVAL_API USwapPlayerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Builds the prompt before display and returns the first eligible button for focus. */
	UButton* SetChoices(AChaosCarnivalPlayerController& Chooser, const TArray<FText>& Names, int32 OfferedRound);
};
