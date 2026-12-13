#include "UI/SwapPlayerWidget.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

void USwapPlayerButton::Configure(AChaosCarnivalPlayerController& Chooser, int32 TargetIndex, int32 OfferedRound)
{
	SubmitChoice.BindUObject(&Chooser, &AChaosCarnivalPlayerController::ServerChooseSwapPlayer, TargetIndex, OfferedRound);
	OnClicked.AddUniqueDynamic(this, &USwapPlayerButton::Choose);
}

void USwapPlayerButton::Choose()
{
	SubmitChoice.ExecuteIfBound();
}

UButton* USwapPlayerWidget::SetChoices(AChaosCarnivalPlayerController& Chooser, const TArray<FText>& Names, int32 OfferedRound)
{
	auto* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;
	auto* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrushColor(FLinearColor(0.018f, 0.085f, 0.08f, 0.96f));
	Panel->SetPadding(FMargin(22));
	auto* PanelSlot = Root->AddChildToOverlay(Panel);
	PanelSlot->SetHorizontalAlignment(HAlign_Center);
	PanelSlot->SetVerticalAlignment(VAlign_Center);

	auto* Choices = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Choices);
	auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
	Title->SetText(NSLOCTEXT("Board", "SwapPositions", "Who do you want to swap places with?"));
	auto Font = Title->GetFont();
	Font.Size = 20;
	Font.TypefaceFontName = TEXT("Bold");
	Title->SetFont(Font);
	Choices->AddChildToVerticalBox(Title)->SetPadding(FMargin(0, 0, 0, 12));

	UButton* FirstButton = nullptr;
	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		// Empty seats are skipped visually, but the server needs the original board index.
		if (Names[Index].IsEmpty()) continue;
		auto* Button = WidgetTree->ConstructWidget<USwapPlayerButton>();
		Button->Configure(Chooser, Index, OfferedRound);
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(Names[Index]);
		Label->SetMargin(FMargin(18, 9));
		Label->SetJustification(ETextJustify::Center);
		Button->SetContent(Label);
		Choices->AddChildToVerticalBox(Button)->SetPadding(FMargin(0, 3));
		if (!FirstButton) FirstButton = Button;
	}
	return FirstButton;
}
