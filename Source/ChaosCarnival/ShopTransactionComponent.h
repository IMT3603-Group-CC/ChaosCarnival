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
    /** Called by the server when this player lands on a shop tile. Opens the shop on their own machine. */
    UFUNCTION(Client, Reliable)
    void ClientOpenShop();
    UFUNCTION(BlueprintCallable, Category = "Shop")
    void CloseShop();
    /** True while the shop menu is on this player's screen. */
    UFUNCTION(BlueprintPure, Category = "Shop")
    bool IsShopOpen() const;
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
