#include "Multiplayer/UI/LobbySlabWidget.h"

#include "Multiplayer/LobbyPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Engine.h"

namespace
{
	// The carnival palette, the same as the tent curtain and the player characters.
	const FLinearColor AgedIvory(0.81f, 0.71f, 0.52f);
	const FLinearColor TarnishedGold(0.69f, 0.35f, 0.065f);
	const FLinearColor Crimson(0.42f, 0.012f, 0.035f);

	void StyleText(UTextBlock* Text, int32 Size, const FLinearColor& Color)
	{
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Font.TypefaceFontName = TEXT("Bold");
		Text->SetFont(Font);
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetShadowOffset(FVector2D(2.0f, 2.0f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.7f));
		Text->SetJustification(ETextJustify::Center);
	}
}

/**
 * Builds the label: the name on top, and "<  Character  >" below it.
 */
void ULobbySlabWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	WidgetTree->RootWidget = Box;

	NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	StyleText(NameText, 26, AgedIvory);
	Box->AddChildToVerticalBox(NameText)->SetHorizontalAlignment(HAlign_Center);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(Row);
	RowSlot->SetHorizontalAlignment(HAlign_Center);
	RowSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));

	PreviousButton = MakeArrow(FText::FromString(TEXT("<")));
	PreviousButton->OnClicked.AddDynamic(this, &ULobbySlabWidget::HandlePreviousClicked);
	Row->AddChildToHorizontalBox(PreviousButton)->SetVerticalAlignment(VAlign_Center);

	CharacterText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	StyleText(CharacterText, 22, TarnishedGold);
	UHorizontalBoxSlot* CharacterSlot = Row->AddChildToHorizontalBox(CharacterText);
	CharacterSlot->SetVerticalAlignment(VAlign_Center);
	CharacterSlot->SetPadding(FMargin(12.0f, 0.0f));

	NextButton = MakeArrow(FText::FromString(TEXT(">")));
	NextButton->OnClicked.AddDynamic(this, &ULobbySlabWidget::HandleNextClicked);
	Row->AddChildToHorizontalBox(NextButton)->SetVerticalAlignment(VAlign_Center);

	ShowPlayer(FText::GetEmpty(), FText::GetEmpty(), false);
}

UButton* ULobbySlabWidget::MakeArrow(const FText& Arrow)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	Button->SetBackgroundColor(Crimson);
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	StyleText(Label, 22, AgedIvory);
	Label->SetText(Arrow);
	Button->SetContent(Label);
	return Button;
}

void ULobbySlabWidget::ShowPlayer(const FText& PlayerName, const FText& CharacterName, bool bCanChange)
{
	if (!NameText)
	{
		return;
	}

	SetVisibility(PlayerName.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	if (!NameText->GetText().EqualTo(PlayerName))
	{
		NameText->SetText(PlayerName);
	}
	if (!CharacterText->GetText().EqualTo(CharacterName))
	{
		CharacterText->SetText(CharacterName);
	}

	// Hidden, not collapsed, so the character's name stays in the middle either way.
	const ESlateVisibility ArrowVisibility = bCanChange ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
	PreviousButton->SetVisibility(ArrowVisibility);
	NextButton->SetVisibility(ArrowVisibility);
}

void ULobbySlabWidget::HandlePreviousClicked()
{
	RequestChange(-1);
}

void ULobbySlabWidget::HandleNextClicked()
{
	RequestChange(1);
}

void ULobbySlabWidget::RequestChange(int32 Direction) const
{
	APlayerController* Controller = GetOwningPlayer();
	if (!Controller && GEngine)
	{
		Controller = GEngine->GetFirstLocalPlayerController(GetWorld());
	}
	if (ALobbyPlayerController* LobbyController = Cast<ALobbyPlayerController>(Controller))
	{
		LobbyController->ServerChangeCharacter(Direction);
	}
}
