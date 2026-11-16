#include "UI/Panels/PathDecision/PathOptionButtonWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void UPathOptionButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (ChooseButton)
	{
		ChooseButton->OnClicked.AddUniqueDynamic(this, &UPathOptionButtonWidget::HandleChooseButtonClicked);
	}
}

void UPathOptionButtonWidget::SetOption(const FBoardPathOption& NewOption)
{
	CurrentOption = NewOption;

	if (LabelText)
	{
		LabelText->SetText(CurrentOption.Label);
	}

	OnOptionSet(CurrentOption);
}

void UPathOptionButtonWidget::HandleChooseButtonClicked()
{
	OnOptionClicked.Broadcast(CurrentOption.ChoiceIndex);
}
