#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShopTransactionComponent.generated.h"

class UItemDefinition;
class UInventoryComponent;
class UTicketComponent;
class UChaosShopWidget;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FShopPurchaseResult, bool, bSuccess, const FText&, Message);

UCLASS(ClassGroup = (Shop), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UShopTransactionComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UShopTransactionComponent();
    // Price is retained for existing Blueprint callers; the server uses the catalog price.
    UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Shop")
    void Server_AttemptPurchase(UItemDefinition* Item, int32 Price);
    bool TryPurchase(UItemDefinition* Item);
    UFUNCTION(BlueprintCallable, Category = "Shop")
    void OpenShop();
    UFUNCTION(BlueprintCallable, Category = "Shop")
    void CloseShop();
    UPROPERTY(BlueprintAssignable, Category = "Shop")
    FShopPurchaseResult OnPurchaseResult;
    UInventoryComponent* GetInventory() const;
    UTicketComponent* GetTickets() const;
private:
    UFUNCTION(Client, Reliable)
    void ClientPurchaseResult(bool bSuccess, const FText& Message);
    UPROPERTY(Transient)
    TObjectPtr<UChaosShopWidget> ShopWidget;
    bool bPreviousMouseCursor = false;
};
