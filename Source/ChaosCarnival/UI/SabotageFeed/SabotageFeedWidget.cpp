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
	if (!MonsterStatus || MonsterStatus->GetText().EqualTo(Message)) return;
	MonsterStatus->SetText(Message);
	MonsterStatusSecondsLeft = Message.IsEmpty() ? 0.f : ShowSeconds;
	MonsterStatus->SetRenderOpacity(1.f);
	MonsterStatus->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void USabotageFeedWidget::AddMessage(const FText& Message, ESabotageMessageTone Tone, bool bMonsterMessage)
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

	Messages.Add({Line, bMonsterMessage ? ShowSeconds : ShowSeconds + FadeSeconds});
}

void USabotageFeedWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (MonsterStatusSecondsLeft > 0.f)
	{
		MonsterStatusSecondsLeft -= InDeltaTime;
		if (MonsterStatusSecondsLeft <= 0.f)
			MonsterStatus->SetVisibility(ESlateVisibility::Collapsed);
		else if (MonsterStatusSecondsLeft < FadeSeconds)
			MonsterStatus->SetRenderOpacity(MonsterStatusSecondsLeft / FadeSeconds);
	}

	for (int32 Index = Messages.Num() - 1; Index >= 0; --Index)
	{
		FShownMessage& Shown = Messages[Index];
		Shown.SecondsLeft -= InDeltaTime;
		if (!Shown.Line.IsValid() || Shown.SecondsLeft <= 0.f)
		{
			RemoveMessage(Index);
		}
		else if (Shown.SecondsLeft < FadeSeconds)
		{
			Shown.Line->SetRenderOpacity(Shown.SecondsLeft / FadeSeconds);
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
