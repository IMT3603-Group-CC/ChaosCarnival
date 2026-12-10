#include "UI/ItemUse/ItemUseWidget.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemDefinition.h"
#include "Items/UtilityItemDefinition.h"
#include "UI/ItemIcon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"

#define LOCTEXT_NAMESPACE "ItemUse"

void UItemUseChoiceButton::Configure(UItemUseWidget* InScreen, UItemDefinition* InItem, AActor* InTarget)
{
	Screen = InScreen;
	Item = InItem;
	Target = InTarget;
	OnClicked.AddUniqueDynamic(this, &UItemUseChoiceButton::Choose);
}

void UItemUseChoiceButton::Choose()
{
	if (Screen)
	{
		Screen->HandleChoice(Item, Target);
	}
}

void UItemUseWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(FLinearColor(0.035f, 0.015f, 0.065f, 0.95f));
	Background->SetPadding(FMargin(32));
	WidgetTree->RootWidget = Background;
	UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>();
	Background->SetContent(Layout);

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>();
	Title->SetText(LOCTEXT("Title", "USE AN ITEM"));
	FSlateFontInfo TitleFont = Title->GetFont();
	TitleFont.Size = 32;
	Title->SetFont(TitleFont);
	Title->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.7f, 0.15f)));
	Layout->AddChildToVerticalBox(Title);

	Prompt = WidgetTree->ConstructWidget<UTextBlock>();
	Prompt->SetAutoWrapText(true);
	Layout->AddChildToVerticalBox(Prompt)->SetPadding(FMargin(0, 12, 0, 16));

	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Layout->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Choices = WidgetTree->ConstructWidget<UVerticalBox>();
	Scroll->AddChild(Choices);

	UButton* BackButton = WidgetTree->ConstructWidget<UButton>();
	BackLabel = WidgetTree->ConstructWidget<UTextBlock>();
	BackLabel->SetMargin(FMargin(12));
	BackButton->SetContent(BackLabel);
	BackButton->OnClicked.AddDynamic(this, &UItemUseWidget::Back);
	Layout->AddChildToVerticalBox(BackButton)->SetPadding(FMargin(8, 16, 8, 0));

	ShowItems();
}

void UItemUseWidget::ShowItems()
{
	PickedWeapon = nullptr;
	Choices->ClearChildren();
	BackLabel->SetText(LOCTEXT("Cancel", "BACK  [Esc]"));

	const APlayerController* Owner = GetOwningPlayer();
	const UInventoryComponent* Inventory = Owner ? Owner->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory || Inventory->GetItems().IsEmpty())
	{
		Prompt->SetText(LOCTEXT("NoItems", "You have no items. Buy some on a shop tile!"));
		return;
	}

	const AChaosCarnivalPlayerState* PlayerState = Owner->GetPlayerState<AChaosCarnivalPlayerState>();
	const UHealthComponent* Health = PlayerState ? PlayerState->GetHealthComponent() : nullptr;
	Prompt->SetText(LOCTEXT("PickItem", "Pick an item. Using one ends your item choice for this turn."));
	for (const FInventoryEntry& Entry : Inventory->GetItems())
	{
		if (!Entry.Item)
		{
			continue;
		}

		// The server won't let a heal go to waste at full health, so it can't be picked then.
		const bool bWastedHeal = UUtilityItemDefinition::IsWastedHeal(*Entry.Item, Health);
		const FText Use = bWastedHeal ? LOCTEXT("FullHealth", "You already have full health")
			: Entry.Item->Type == EItemType::Weapon ? LOCTEXT("WeaponUse", "Pick a rival to hit")
			: Entry.Item->Type == EItemType::Trap ? LOCTEXT("TrapUse", "Drops on the tile you stand on")
			: LOCTEXT("SelfUse", "Used on you");
		UItemUseChoiceButton* Choice = AddChoice(FText::Format(LOCTEXT("ItemChoice", "{0}  x{1}   |   {2}\n{3}\n{4}"),
			Entry.Item->Name, FText::AsNumber(Entry.Quantity), UEnum::GetDisplayValueAsText(Entry.Item->Type),
			Entry.Item->Description, Use), Entry.Item, nullptr);
		Choice->SetIsEnabled(!bWastedHeal);
	}
}

void UItemUseWidget::ShowRivals(UItemDefinition* Weapon)
{
	PickedWeapon = Weapon;
	Choices->ClearChildren();
	BackLabel->SetText(LOCTEXT("BackToItems", "BACK TO ITEMS  [Esc]"));

	const TArray<AChaosCarnivalPlayerState*> Rivals = GetRivals(GetOwningPlayer());
	Prompt->SetText(Rivals.IsEmpty()
		? LOCTEXT("NoRivals", "There is nobody left to hit.")
		: FText::Format(LOCTEXT("PickRival", "Who gets the {0}?"), Weapon->Name));
	for (AChaosCarnivalPlayerState* Rival : Rivals)
	{
		AddChoice(FText::FromString(Rival->GetPlayerName()), Weapon, Rival);
	}
}

TArray<AChaosCarnivalPlayerState*> UItemUseWidget::GetRivals(const APlayerController* Owner)
{
	TArray<AChaosCarnivalPlayerState*> Rivals;
	const UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return Rivals;
	}

	for (APlayerState* PlayerState : GameState->PlayerArray)
	{
		AChaosCarnivalPlayerState* Rival = Cast<AChaosCarnivalPlayerState>(PlayerState);
		const UHealthComponent* Health = Rival ? Rival->GetHealthComponent() : nullptr;
		// Eliminated players and watchers are spectators, and the server won't let them be targeted.
		if (Rival && Rival != Owner->PlayerState && !Rival->IsSpectator() && !(Health && Health->IsDead()))
		{
			Rivals.Add(Rival);
		}
	}
	return Rivals;
}

UItemUseChoiceButton* UItemUseWidget::AddChoice(const FText& Label, UItemDefinition* Item, AActor* Target)
{
	UItemUseChoiceButton* Button = WidgetTree->ConstructWidget<UItemUseChoiceButton>();
	Button->SetBackgroundColor(FLinearColor(0.22f, 0.08f, 0.34f));
	Button->Configure(this, Item, Target);

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetText(Label);
	Text->SetAutoWrapText(true);
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = 18;
	Text->SetFont(Font);
	Text->SetMargin(FMargin(16));
	// Items show their icon; the rival choices for a weapon don't.
	Button->SetContent(Target ? Text : ItemIconUI::WithIcon(*WidgetTree, Item, Text, 72));

	Choices->AddChildToVerticalBox(Button)->SetPadding(FMargin(0, 0, 0, 8));
	return Button;
}

void UItemUseWidget::HandleChoice(UItemDefinition* Item, AActor* Target)
{
	if (!Item || bClosed)
	{
		return;
	}

	// A weapon needs a rival first.
	if (Item->Type == EItemType::Weapon && !Target)
	{
		ShowRivals(Item);
		return;
	}

	if (AChaosCarnivalPlayerController* Owner = Cast<AChaosCarnivalPlayerController>(GetOwningPlayer()))
	{
		Owner->RequestUseItem(Item, Target);
		Close(true);
	}
}

void UItemUseWidget::Back()
{
	if (PickedWeapon)
	{
		ShowItems();
	}
	else
	{
		Cancel();
	}
}

void UItemUseWidget::Cancel()
{
	Close(false);
}

void UItemUseWidget::Close(bool bItemRequested)
{
	if (bClosed)
	{
		return;
	}
	bClosed = true;
	RemoveFromParent();
	OnClosed.Broadcast(bItemRequested);
}

FReply UItemUseWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape)
	{
		Back();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

#undef LOCTEXT_NAMESPACE
