#include "UI/SabotageFeed/SabotageFeedWidget.h"
#include "Monsters/BoardMonster.h"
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
}

void USabotageFeedWidget::SetThornmantleReveal(const AThornmantle* Thorn)
{
	const int32 Rounds = Thorn ? Thorn->RoundsLeft : 0;
	if (Rounds == ShownBlockingRounds) return;
	ShownBlockingRounds = Rounds;
	const int32 Index = Messages.IndexOfByPredicate([this](const FShownMessage& Message) { return Message.Line == RevealLine; });
	if (Index != INDEX_NONE)
		RemoveMessage(Index);
	RevealLine = Rounds > 0 ? AddMessage(Thorn->Status(), ESabotageMessageTone::Others, true) : nullptr;
}

UBorder* USabotageFeedWidget::AddMessage(const FText& Message, ESabotageMessageTone Tone, bool bMonsterMessage)
{
	if (!List || Message.IsEmpty())
	{
		return nullptr;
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
	return Line;
}

void USabotageFeedWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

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
