#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TurnSystem/SlotChoiceTypes.h"
#include "SlotChoiceButtonWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;

/** @brief Fired when the player clicks a slot value button. The int32 is the value's FSlotChoiceOption::ReelIndex. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSlotChoiceClicked, int32);

/**
 * @brief One button in the slot choice panel: the value one reel rolled.
 *
 * Make a Widget Blueprint with this class as parent (WBP_SlotChoiceButton) that contains:
 * - a Button named "ChooseButton"
 * - a Text Block named "ValueText" (code sets the number)
 * - optionally a Text Block named "SymbolText" (code sets the symbol name)
 * - optionally an Image named "SymbolIcon" (set it in On Option Set from Option > Symbol)
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API USlotChoiceButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Shows this value on the button: sets ValueText and SymbolText, then fires On Option Set.
	 * @param NewOption The value this button chooses.
	 */
	UFUNCTION(BlueprintCallable, Category="Slot Choice")
	void SetOption(const FSlotChoiceOption& NewOption);

	/** @brief The value this button chooses. */
	UFUNCTION(BlueprintPure, Category="Slot Choice")
	const FSlotChoiceOption& GetOption() const { return CurrentOption; }

	/** @brief Fired with the value's ReelIndex when the button is clicked. */
	FOnSlotChoiceClicked OnOptionClicked;

	/**
	 * @brief Called at the end of SetOption, e.g. to pick the icon for Option.Symbol in SymbolIcon.
	 * In the Widget Blueprint's graph: right-click > Add Event > Event On Option Set.
	 * @param Option The value this button now chooses.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="Slot Choice")
	void OnOptionSet(const FSlotChoiceOption& Option);

protected:
	/** @brief Listens for clicks on ChooseButton. */
	virtual void NativeOnInitialized() override;

	/** @brief The clickable button. Must be named "ChooseButton". */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Slot Choice")
	TObjectPtr<UButton> ChooseButton;

	/** @brief Shows how many tiles this value moves. Must be named "ValueText". */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Slot Choice")
	TObjectPtr<UTextBlock> ValueText;

	/** @brief Optional, named "SymbolText": shows the symbol's name ("Apple", "Seven"...). */
	UPROPERTY(meta=(BindWidgetOptional), BlueprintReadOnly, Category="Slot Choice")
	TObjectPtr<UTextBlock> SymbolText;

	/** @brief Optional image named "SymbolIcon". Code does not change it; set it in On Option Set. */
	UPROPERTY(meta=(BindWidgetOptional), BlueprintReadOnly, Category="Slot Choice")
	TObjectPtr<UImage> SymbolIcon;

private:
	UFUNCTION()
	void HandleChooseButtonClicked();

	/** @brief The value this button chooses. */
	UPROPERTY(Transient)
	FSlotChoiceOption CurrentOption;
};
