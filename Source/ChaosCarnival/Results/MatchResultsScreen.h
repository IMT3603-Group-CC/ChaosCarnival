#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MatchResultsScreen.generated.h"

class ATurnManager;
class SWidget;

/**
 * Sends players to the results screen once the match is over.
 *
 * Put it in the level together with a TurnManager. When the TurnManager ends the game,
 * the results are shown on top of the board with the winner.
 */
UCLASS()
class CHAOSCARNIVAL_API AMatchResultsScreen : public AActor
{
	GENERATED_BODY()

public:
	AMatchResultsScreen();

protected:
	/** Finds the TurnManager and waits for the game to end. */
	virtual void BeginPlay() override;

	/** Removes the results screen when the level ends. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Leave empty to use the first TurnManager found in the level. */
	UPROPERTY(EditAnywhere, Category = "Results")
	TObjectPtr<ATurnManager> TurnManager;

	/** Called when the TurnManager ends the game. */
	UFUNCTION()
	void HandleGameOver();

	void ShowResults();
	void HideResults();

	/** Describes who won and how. */
	FText GetResultText() const;

	TSharedPtr<SWidget> ResultsWidget;
};
