#include "UI/SabotageFeed/SabotageFeedWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

void USabotageFeedWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::HitTestInvisible);

	// Fills the screen; the messages stack from the top, centred, below the player cards.
	List = WidgetTree->ConstructWidget<UVerticalBox>();
	WidgetTree->RootWidget = List;
	List->SetRenderTranslation(FVector2D(0, 170));
	MonsterStatus = WidgetTree->ConstructWidget<UTextBlock>();
	MonsterStatus->SetShadowOffset(FVector2D(1,1));
	MonsterStatus->SetShadowColorAndOpacity(FLinearColor::Black);
	MonsterStatus->SetVisibility(ESlateVisibility::Collapsed);
	List->AddChildToVerticalBox(MonsterStatus)->SetHorizontalAlignment(HAlign_Center);
}

void USabotageFeedWidget::SetMonsterStatus(const FText& Message)
{
	if (!MonsterStatus) return;
	MonsterStatus->SetText(Message);
	MonsterStatus->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void USabotageFeedWidget::AddMessage(const FText& Message, ESabotageMessageTone Tone)
{
	if (!List || Message.IsEmpty())
	{
		return;
	}

	while (Messages.Num() >= MaxMessages)
	{
		RemoveMessage(0);
	}

	const FLinearColor Background = Tone == ESabotageMessageTone::HitYou ? FLinearColor(0.45f, 0.04f, 0.06f, 0.92f)
		: Tone == ESabotageMessageTone::ByYou ? FLinearColor(0.05f, 0.32f, 0.1f, 0.92f)
		: FLinearColor(0.16f, 0.06f, 0.26f, 0.88f);

	UBorder* Line = WidgetTree->ConstructWidget<UBorder>();
	Line->SetBrushColor(Background);
	Line->SetPadding(FMargin(20, 10));

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetText(Message);
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = 20;
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Text->SetShadowOffset(FVector2D(1, 1));
	Text->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.6f));
	Line->SetContent(Text);

	UVerticalBoxSlot* LineSlot = List->AddChildToVerticalBox(Line);
	LineSlot->SetHorizontalAlignment(HAlign_Center);
	LineSlot->SetPadding(FMargin(0, 0, 0, 6));

	Messages.Add({Line, 0.f});
}

void USabotageFeedWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	for (int32 Index = Messages.Num() - 1; Index >= 0; --Index)
	{
		FShownMessage& Shown = Messages[Index];
		Shown.Age += InDeltaTime;
		const float FadeAge = Shown.Age - ShowSeconds;
		if (!Shown.Line.IsValid() || FadeAge >= FadeSeconds)
		{
			RemoveMessage(Index);
		}
		else if (FadeAge > 0.f)
		{
			Shown.Line->SetRenderOpacity(1.f - FadeAge / FadeSeconds);
		}
	}
}

void USabotageFeedWidget::RemoveMessage(int32 Index)
{
	if (UBorder* Line = Messages[Index].Line.Get())
	{
		Line->RemoveFromParent();
	}
	Messages.RemoveAt(Index);
}
