#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TurnSystem/BoardPathTypes.h"
#include "PathOptionButtonWidget.generated.h"

class UButton;
class UTextBlock;

/** @brief Fired when the player clicks a path button. The int32 is the path's FBoardPathOption::ChoiceIndex. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPathOptionClicked, int32);

/**
 * @brief One button in the path decision panel. Shows only the path's label, e.g. "Left", "Straight" or "Right".
 *
 * Make a Widget Blueprint with this class as parent (WBP_PathOptionButton) that contains:
 * - a Button named "ChooseButton"
 * - a Text Block named "LabelText"
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UPathOptionButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Shows this path on the button: sets the label text and fires On Option Set.
	 * @param NewOption The path this button chooses.
	 */
	UFUNCTION(BlueprintCallable, Category="Path Decision")
	void SetOption(const FBoardPathOption& NewOption);

	/** @brief The path this button chooses. */
	UFUNCTION(BlueprintPure, Category="Path Decision")
	const FBoardPathOption& GetOption() const { return CurrentOption; }

	/** @brief Fired with the path's ChoiceIndex when the button is clicked. */
	FOnPathOptionClicked OnOptionClicked;

protected:
	/** @brief Listens for clicks on ChooseButton. */
	virtual void NativeOnInitialized() override;

	/**
	 * @brief Called after SetOption has shown the label, for any extra Blueprint setup of the button.
	 * @param Option The path this button now chooses.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="Path Decision")
	void OnOptionSet(const FBoardPathOption& Option);

	/** @brief The clickable button. Must be named "ChooseButton". */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Path Decision")
	TObjectPtr<UButton> ChooseButton;

	/**
	 * @brief Shows FBoardPathOption::Label: "Left", "Straight" or "Right", or "Path 2", "Path 3"... for the middle
	 * paths at a fork with four or more paths. Must be named "LabelText".
	 */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Path Decision")
	TObjectPtr<UTextBlock> LabelText;

private:
	UFUNCTION()
	void HandleChooseButtonClicked();

	/** @brief The path this button chooses. */
	UPROPERTY(Transient)
	FBoardPathOption CurrentOption;
};
