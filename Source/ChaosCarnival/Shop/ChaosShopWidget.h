#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "ChaosShopWidget.generated.h"

class UShopTransactionComponent;
class UItemDefinition;
class UTextBlock;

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

/** Default eight-item shop, also usable without a Blueprint widget asset. */
UCLASS()
class CHAOSCARNIVAL_API UChaosShopWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetShop(UShopTransactionComponent* InShop);
protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
private:
    UPROPERTY(Transient)
    TObjectPtr<UShopTransactionComponent> Shop;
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
};
