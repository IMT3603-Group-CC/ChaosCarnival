#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "ChaosShopWidget.generated.h"

class UShopTransactionComponent;
class UItemDefinition;
class UInventoryComponent;
class UTicketComponent;
class UTextBlock;
class UWidget;

UCLASS()
class CHAOSCARNIVAL_API UChaosShopBuyButton : public UButton
{
    GENERATED_BODY()
public:
    void Configure(UShopTransactionComponent* InShop, UItemDefinition* InItem);
    UPROPERTY(Transient)
    TObjectPtr<UItemDefinition> Item;
private:
    UPROPERTY(Transient)
    TObjectPtr<UShopTransactionComponent> Shop;
    UFUNCTION()
    void Buy();
};

/** Default nine-item shop, also usable without a Blueprint widget asset. */
UCLASS()
class CHAOSCARNIVAL_API UChaosShopWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetShop(UShopTransactionComponent* InShop);
    /** True if the item's buy button is enabled: the player can afford it and has room for it. */
    bool CanBuy(const UItemDefinition* Item) const;
    /** Slides the shop panel in from the right side of the screen. */
    void PlayIntro();
    /** Width of the shop panel on the right side of the screen. The rest shows the shop camera. */
    static constexpr float PanelWidth = 780.f;
    /** Seconds the panel takes to slide in. */
    static constexpr float IntroSeconds = 0.35f;
    /** Seconds after the bell or the till that the barker speaks. */
    static constexpr float BarkerDelay = 0.4f;
protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeDestruct() override;
    /** Only animates the slide-in; the shop's values update from the change events, not here. */
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
private:
    UPROPERTY(Transient)
    TObjectPtr<UShopTransactionComponent> Shop;
    /** The panel with the shop's contents, on the right side of the screen. */
    UPROPERTY(Transient)
    TObjectPtr<UWidget> Panel;
    float IntroElapsed = 0.f;
    bool bPlayingIntro = false;
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Balance;
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Feedback;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UChaosShopBuyButton>> BuyButtons;
    UFUNCTION()
    void Close();
    UFUNCTION()
    void PurchaseResult(bool bSuccess, const FText& Message);

    /** Shows the player's tickets and enables only the items they can buy. Runs when the tickets or inventory change. */
    void Refresh();
    UFUNCTION()
    void HandleTicketsChanged(int32 NewTickets, int32 Delta);
    UFUNCTION()
    void HandleInventoryChanged();
    /** Stops listening to the current shop, tickets and inventory. */
    void Unbind();

    /** The tickets and inventory being listened to, so they can be unbound even if the player changes. */
    TWeakObjectPtr<UTicketComponent> BoundTickets;
    TWeakObjectPtr<UInventoryComponent> BoundInventory;
};
