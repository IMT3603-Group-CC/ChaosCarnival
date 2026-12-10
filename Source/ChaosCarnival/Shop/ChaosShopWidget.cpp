#include "Shop/ChaosShopWidget.h"
#include "Audio/GameSounds.h"
#include "Shop/ChaosShopCatalog.h"
#include "UI/ItemIcon.h"
#include "ShopTransactionComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/UniformGridPanel.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"

void UChaosShopBuyButton::Configure(UShopTransactionComponent* InShop, UItemDefinition* InItem)
{
    Shop = InShop;
    Item = InItem;
    OnClicked.AddUniqueDynamic(this, &UChaosShopBuyButton::Buy);
}

void UChaosShopBuyButton::Buy()
{
    if (Shop && Item) Shop->Server_AttemptPurchase(Item, Item->Price);
}

void UChaosShopWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);
    // A panel on the right; the rest of the screen shows the shop through the shop camera.
    UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
    WidgetTree->RootWidget = Root;
    USizeBox* PanelBox = WidgetTree->ConstructWidget<USizeBox>();
    PanelBox->SetWidthOverride(PanelWidth);
    UOverlaySlot* PanelSlot = Root->AddChildToOverlay(PanelBox);
    PanelSlot->SetHorizontalAlignment(HAlign_Right);
    PanelSlot->SetVerticalAlignment(VAlign_Fill);
    PanelSlot->SetPadding(FMargin(0, 24, 24, 24));
    Panel = PanelBox;
    UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
    Background->SetBrushColor(FLinearColor(0.035f, 0.015f, 0.065f, 0.93f));
    Background->SetPadding(FMargin(32));
    PanelBox->SetContent(Background);
    UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>();
    Background->SetContent(Layout);

    UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>();
    Title->SetText(NSLOCTEXT("Shop", "Title", "CHAOS EMPORIUM"));
    FSlateFontInfo TitleFont = Title->GetFont();
    TitleFont.Size = 32;
    Title->SetFont(TitleFont);
    Title->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.7f, 0.15f)));
    Layout->AddChildToVerticalBox(Title);
    Balance = WidgetTree->ConstructWidget<UTextBlock>();
    Layout->AddChildToVerticalBox(Balance)->SetPadding(FMargin(0, 12));
    Feedback = WidgetTree->ConstructWidget<UTextBlock>();
    Feedback->SetText(NSLOCTEXT("Shop", "Welcome", "Nine ways to turn the carnival upside down. Pick your chaos!"));
    Feedback->SetAutoWrapText(true);
    Layout->AddChildToVerticalBox(Feedback)->SetPadding(FMargin(0, 0, 0, 16));

    UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
    Layout->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>();
    Grid->SetSlotPadding(FMargin(8));
    Scroll->AddChild(Grid);
    const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
    for (int32 Index = 0; Index < Items.Num(); ++Index)
    {
        UItemDefinition* Item = Items[Index];
        UChaosShopBuyButton* Button = WidgetTree->ConstructWidget<UChaosShopBuyButton>();
        Button->Item = Item;
        Button->SetBackgroundColor(FLinearColor(0.22f, 0.08f, 0.34f));
        UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
        Label->SetText(FText::Format(NSLOCTEXT("Shop", "Card", "{0}   |   {1} tickets\n{2}\n{3}\nBUY"),
            Item->Name, FText::AsNumber(Item->Price), UEnum::GetDisplayValueAsText(Item->Type), Item->Description));
        Label->SetAutoWrapText(true);
        Label->SetMinDesiredWidth(240);
        FSlateFontInfo Font = Label->GetFont();
        Font.Size = 18;
        Label->SetFont(Font);
        Label->SetMargin(FMargin(16));
        Button->SetContent(ItemIconUI::WithIcon(*WidgetTree, Item, Label, 88));
        Grid->AddChildToUniformGrid(Button, Index / 2, Index % 2);
        BuyButtons.Add(Button);
    }
    UButton* CloseButton = WidgetTree->ConstructWidget<UButton>();
    UTextBlock* CloseLabel = WidgetTree->ConstructWidget<UTextBlock>();
    CloseLabel->SetText(NSLOCTEXT("Shop", "Close", "BACK TO THE CARNIVAL  [Esc]"));
    CloseLabel->SetMargin(FMargin(12));
    CloseButton->SetContent(CloseLabel);
    CloseButton->OnClicked.AddDynamic(this, &UChaosShopWidget::Close);
    Layout->AddChildToVerticalBox(CloseButton)->SetPadding(FMargin(8, 16, 8, 0));
}

void UChaosShopWidget::SetShop(UShopTransactionComponent* InShop)
{
    Unbind();
    Shop = InShop;
    if (Shop)
    {
        Shop->OnPurchaseResult.AddDynamic(this, &UChaosShopWidget::PurchaseResult);
        BoundTickets = Shop->GetTickets();
        BoundInventory = Shop->GetInventory();
    }
    // Updates come from the components (on clients through replication), not every frame.
    if (BoundTickets.IsValid()) BoundTickets->OnTicketsChanged.AddUniqueDynamic(this, &UChaosShopWidget::HandleTicketsChanged);
    if (BoundInventory.IsValid()) BoundInventory->OnInventoryChanged.AddUniqueDynamic(this, &UChaosShopWidget::HandleInventoryChanged);
    for (UChaosShopBuyButton* Button : BuyButtons) Button->Configure(Shop, Button->Item);
    Refresh();
}

void UChaosShopWidget::Refresh()
{
    const UTicketComponent* Tickets = BoundTickets.Get();
    const UInventoryComponent* Inventory = BoundInventory.Get();
    Balance->SetText(FText::Format(NSLOCTEXT("Shop", "Balance", "Your tickets: {0}"), FText::AsNumber(Tickets ? Tickets->GetTickets() : 0)));
    for (UChaosShopBuyButton* Button : BuyButtons)
    {
        Button->SetIsEnabled(Tickets && Inventory && Tickets->CanAfford(Button->Item->Price) && Inventory->CanAddItem(Button->Item, 1));
    }
}

void UChaosShopWidget::PlayIntro()
{
    // The bell, then the barker: a welcome, or a word to a player who can't afford anything.
    const UGameSounds& Sounds = UGameSounds::Get();
    const UTicketComponent* Tickets = BoundTickets.Get();
    const bool bCanAffordAny = Tickets && BuyButtons.ContainsByPredicate([Tickets](const UChaosShopBuyButton* Button)
    {
        return Button->Item && Tickets->CanAfford(Button->Item->Price);
    });
    UGameSounds::Play(this, Sounds.ShopBell);
    UGameSounds::Play(this, bCanAffordAny ? Sounds.ShopWelcome : Sounds.NotEnoughTickets, BarkerDelay);

    IntroElapsed = 0.f;
    bPlayingIntro = true;
    Panel->SetRenderTranslation(FVector2D(PanelWidth + 48.f, 0));
    Panel->SetRenderOpacity(0.f);
}

void UChaosShopWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    if (!bPlayingIntro) return;
    IntroElapsed += DeltaTime;
    const float Alpha = FMath::Clamp(IntroElapsed / IntroSeconds, 0.f, 1.f);
    const float Eased = FMath::InterpEaseOut(0.f, 1.f, Alpha, 3.f);
    Panel->SetRenderTranslation(FVector2D((1.f - Eased) * (PanelWidth + 48.f), 0));
    Panel->SetRenderOpacity(Eased);
    bPlayingIntro = Alpha < 1.f;
}

bool UChaosShopWidget::CanBuy(const UItemDefinition* Item) const
{
    for (const UChaosShopBuyButton* Button : BuyButtons)
    {
        if (Button->Item == Item) return Button->GetIsEnabled();
    }
    return false;
}

void UChaosShopWidget::HandleTicketsChanged(int32 NewTickets, int32 Delta)
{
    Refresh();
}

void UChaosShopWidget::HandleInventoryChanged()
{
    Refresh();
}

void UChaosShopWidget::Unbind()
{
    if (Shop) Shop->OnPurchaseResult.RemoveDynamic(this, &UChaosShopWidget::PurchaseResult);
    if (BoundTickets.IsValid()) BoundTickets->OnTicketsChanged.RemoveDynamic(this, &UChaosShopWidget::HandleTicketsChanged);
    if (BoundInventory.IsValid()) BoundInventory->OnInventoryChanged.RemoveDynamic(this, &UChaosShopWidget::HandleInventoryChanged);
    BoundTickets.Reset();
    BoundInventory.Reset();
}

void UChaosShopWidget::PurchaseResult(bool bSuccess, const FText& Message)
{
    const UGameSounds& Sounds = UGameSounds::Get();
    UGameSounds::Play(this, bSuccess ? Sounds.ShopBuy : Sounds.ShopDenied);
    if (bSuccess)
    {
        UGameSounds::Play(this, Sounds.Sold, BarkerDelay);
    }
    Feedback->SetText(Message);
    Feedback->SetColorAndOpacity(FSlateColor(bSuccess ? FLinearColor(0.3f, 1.f, 0.6f) : FLinearColor(1.f, 0.4f, 0.3f)));
}

void UChaosShopWidget::NativeDestruct()
{
    Unbind();
    Super::NativeDestruct();
}

void UChaosShopWidget::Close()
{
    if (Shop) Shop->CloseShop();
}

FReply UChaosShopWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::Escape)
    {
        Close();
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geometry, Event);
}
