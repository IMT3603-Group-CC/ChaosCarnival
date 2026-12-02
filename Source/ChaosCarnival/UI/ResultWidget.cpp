#include "UI/ResultWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"

void UResultWidget::SetStandings(const TArray<FString>& Lines)
{
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
	WidgetTree->RootWidget = Panel;
	Panel->SetBrushColor(FLinearColor(0.045f, 0.016f, 0.038f, 0.97f));
	Panel->SetPadding(FMargin(36.f, 20.f));
	Panel->SetHorizontalAlignment(HAlign_Center);
	Panel->SetVerticalAlignment(VAlign_Center);
	UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(List);

	auto AddLine = [&](const FText& Text, int32 Size, const FLinearColor& Color)
	{
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(Text);
		auto Font = Label->GetFont();
		Font.Size = Size;
		Label->SetFont(Font);
		Label->SetColorAndOpacity(FSlateColor(Color));
		List->AddChildToVerticalBox(Label);
	};
	AddLine(NSLOCTEXT("Minigame", "Standings", "Minigame results"), 28, FLinearColor(1.f, 0.72f, 0.24f));
	for (const FString& Line : Lines)
	{
		AddLine(FText::FromString(Line), 21, FLinearColor::White);
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
}
