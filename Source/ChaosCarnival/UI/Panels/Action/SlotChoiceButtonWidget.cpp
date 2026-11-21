#include "UI/Panels/Action/SlotChoiceButtonWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void USlotChoiceButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (ChooseButton)
	{
		ChooseButton->OnClicked.AddUniqueDynamic(this, &USlotChoiceButtonWidget::HandleChooseButtonClicked);
	}
}

void USlotChoiceButtonWidget::SetOption(const FSlotChoiceOption& NewOption)
{
	CurrentOption = NewOption;

	if (ValueText)
	{
		// "Spin again" has no value to move.
		ValueText->SetText(CurrentOption.bSpinAgain
			? NSLOCTEXT("SlotChoice", "SpinAgainValue", "Spin")
			: FText::AsNumber(CurrentOption.Value));
	}
	if (SymbolText)
	{
		SymbolText->SetText(CurrentOption.SymbolName);
	}

	OnOptionSet(CurrentOption);
}

void USlotChoiceButtonWidget::HandleChooseButtonClicked()
{
	OnOptionClicked.Broadcast(CurrentOption.ReelIndex);
}
