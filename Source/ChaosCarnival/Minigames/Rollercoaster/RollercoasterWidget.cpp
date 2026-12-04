#include "RollercoasterWidget.h"

#include "Minigames/Rollercoaster/RollercoasterCart.h"
#include "Minigames/Rollercoaster/RollercoasterPlayerComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

#define LOCTEXT_NAMESPACE "RollercoasterWidget"

namespace
{
	constexpr float NameWidth = 180.f;
	constexpr float BarWidth = 300.f;
	constexpr float BarHeight = 22.f;
	constexpr float ScoreWidth = 80.f;

	const FLinearColor PanelColor(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor QuietColor(0.2f, 0.85f, 0.3f);
	const FLinearColor MediumColor(1.f, 0.8f, 0.1f);
	const FLinearColor LoudColor(1.f, 0.2f, 0.15f);

	void SetFontSize(UTextBlock* Text, int32 Size)
	{
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}

	FLinearColor LoudnessColor(float Loudness)
	{
		if (Loudness >= 0.8f)
		{
			return LoudColor;
		}
		return Loudness >= 0.4f ? MediumColor : QuietColor;
	}
}

/**
 * Connects the board to the player's component.
 * @param InComponent The player's Scream Coaster component
 */
void URollercoasterWidget::SetComponent(URollercoasterPlayerComponent* InComponent)
{
	Component = InComponent;
}

/**
 * Builds the panel: a status line above one row per player. Rows are added as players appear in the view.
 */
void URollercoasterWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	WidgetTree->RootWidget = Canvas;

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Panel->SetBrushColor(PanelColor);
	Panel->SetPadding(FMargin(16.f));

	UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Panel);
	PanelSlot->SetAutoSize(true);
	PanelSlot->SetPosition(FVector2D(24.f, 24.f));

	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Panel->SetContent(Content);

	StatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	SetFontSize(StatusText, 28);
	StatusText->SetText(LOCTEXT("GetReady", "Get ready..."));
	Content->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));

	RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Content->AddChildToVerticalBox(RowBox);
}

/**
 * Adds a row: name, loudness bar and score.
 */
void URollercoasterWidget::AddRow()
{
	UHorizontalBox* RowWidget = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	RowBox->AddChildToVerticalBox(RowWidget)->SetPadding(FMargin(0.f, 3.f));

	FRollercoasterWidgetRow& Row = Rows.AddDefaulted_GetRef();

	// Name, fixed width so the bars line up.
	USizeBox* NameBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	NameBox->SetWidthOverride(NameWidth);
	Row.Name = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	SetFontSize(Row.Name, 18);
	NameBox->SetContent(Row.Name);
	RowWidget->AddChildToHorizontalBox(NameBox)->SetVerticalAlignment(VAlign_Center);

	// Loudness bar.
	USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	BarBox->SetWidthOverride(BarWidth);
	BarBox->SetHeightOverride(BarHeight);
	Row.Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass());
	Row.Bar->SetPercent(0.f);
	BarBox->SetContent(Row.Bar);
	UHorizontalBoxSlot* BarSlot = RowWidget->AddChildToHorizontalBox(BarBox);
	BarSlot->SetVerticalAlignment(VAlign_Center);
	BarSlot->SetPadding(FMargin(8.f, 0.f));

	// Score, right-aligned.
	USizeBox* ScoreBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ScoreBox->SetWidthOverride(ScoreWidth);
	Row.Score = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	SetFontSize(Row.Score, 18);
	Row.Score->SetJustification(ETextJustify::Right);
	ScoreBox->SetContent(Row.Score);
	RowWidget->AddChildToHorizontalBox(ScoreBox)->SetVerticalAlignment(VAlign_Center);
}

/**
 * Updates the status line and every player's row from the view.
 */
void URollercoasterWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const URollercoasterPlayerComponent* CurrentComponent = Component.Get();
	if (!CurrentComponent)
	{
		return;
	}

	const FRollercoasterView& View = CurrentComponent->GetView();
	StatusText->SetText(GetStatusText(View));
	StatusText->SetColorAndOpacity(FSlateColor(GetStatusColor(View)));

	while (Rows.Num() < View.Rows.Num())
	{
		AddRow();
	}

	// Players never leave mid-ride, so there are never more rows than players.
	for (int32 Index = 0; Index < View.Rows.Num(); Index++)
	{
		const FRollercoasterRow& Data = View.Rows[Index];

		// Your own bar comes straight from your mic, so it reacts instantly instead of after a round trip.
		const float Loudness = (Data.bIsYou && !View.bFinished) ? CurrentComponent->GetLocalLoudness() : Data.Loudness;

		Rows[Index].Name->SetText(Data.bIsYou
			? FText::Format(LOCTEXT("You", "{0} (you)"), FText::FromString(Data.PlayerName))
			: FText::FromString(Data.PlayerName));
		Rows[Index].Bar->SetPercent(Loudness);
		Rows[Index].Bar->SetFillColorAndOpacity(LoudnessColor(Loudness));
		Rows[Index].Score->SetText(FText::AsNumber(FMath::RoundToInt(Data.Score)));
	}
}

/**
 * @return What is happening right now: the countdown, the ride, or the player's final place
 */
FText URollercoasterWidget::GetStatusText(const FRollercoasterView& View) const
{
	if (View.bFinished)
	{
		// Place = 1 + the number of players with a higher score, so ties share a place.
		const FRollercoasterRow* Me = View.Rows.FindByPredicate([](const FRollercoasterRow& Row) { return Row.bIsYou; });
		if (!Me)
		{
			return LOCTEXT("RideOver", "Ride over!");
		}

		int32 Place = 1;
		for (const FRollercoasterRow& Row : View.Rows)
		{
			if (Row.Score > Me->Score)
			{
				Place++;
			}
		}

		return FText::Format(LOCTEXT("Placed", "Ride over! You placed {0}"), FText::AsNumber(Place));
	}

	const ARollercoasterCart* Cart = View.Cart;
	if (!Cart)
	{
		return LOCTEXT("GetReady", "Get ready...");
	}

	if (Cart->IsRiding())
	{
		switch (View.Section)
		{
		case ERollercoasterSection::Drop:
			return LOCTEXT("ScreamDrop", "SCREAM!!!");
		case ERollercoasterSection::Climb:
			return LOCTEXT("QuietClimb", "Shhh... going up! Screaming loses points");
		default:
			return LOCTEXT("Scream", "Scream!");
		}
	}

	if (Cart->HasFinishedRide())
	{
		return LOCTEXT("RideOver", "Ride over!");
	}

	const float RideTime = Cart->GetRideTime();
	if (RideTime < 0.f)
	{
		return FText::Format(LOCTEXT("Countdown", "Get ready... {0}"), FText::AsNumber(FMath::CeilToInt(-RideTime)));
	}

	return LOCTEXT("GetReady", "Get ready...");
}

/**
 * @return Red while climbing (keep quiet), green on drops (scream), white otherwise
 */
FLinearColor URollercoasterWidget::GetStatusColor(const FRollercoasterView& View) const
{
	const ARollercoasterCart* Cart = View.Cart;
	if (View.bFinished || !Cart || !Cart->IsRiding())
	{
		return FLinearColor::White;
	}

	switch (View.Section)
	{
	case ERollercoasterSection::Drop:
		return QuietColor;
	case ERollercoasterSection::Climb:
		return LoudColor;
	default:
		return FLinearColor::White;
	}
}

#undef LOCTEXT_NAMESPACE
