#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "ShopTransactionComponent.generated.h"

class UItemDefinition;
class UInventoryComponent;
class UTicketComponent;
class UChaosShopWidget;
class AShopCamera;
class USpringArmComponent;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FShopPurchaseResult, bool, bSuccess, const FText&, Message);

UCLASS(ClassGroup = (Shop), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UShopTransactionComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UShopTransactionComponent();
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    // Price is retained for existing Blueprint callers; the server uses the catalog price.
    UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Shop")
    void Server_AttemptPurchase(UItemDefinition* Item, int32 Price);
    bool TryPurchase(UItemDefinition* Item);
    /**
     * Opens the shop menu on this player's machine and moves the camera to the shop.
     * @param ShopTile The shop tile the player is on. If null, the player's current tile is used.
     */
    UFUNCTION(BlueprintCallable, Category = "Shop")
    void OpenShop(const AActor* ShopTile = nullptr);
    /**
     * Called by the server when this player lands on a shop tile. Opens the shop on their own machine.
     * @param ShopTile The tile, sent along because the player's replicated CurrentTile may arrive after this call.
     */
    UFUNCTION(Client, Reliable)
    void ClientOpenShop(const AActor* ShopTile);
    UFUNCTION(BlueprintCallable, Category = "Shop")
    void CloseShop();
    /** True while the shop is open on this player's screen, including while the camera flies to it. */
    UFUNCTION(BlueprintPure, Category = "Shop")
    bool IsShopOpen() const;
    UPROPERTY(BlueprintAssignable, Category = "Shop")
    FShopPurchaseResult OnPurchaseResult;

    /**
     * Stalls the shop camera can frame. When the shop opens, the closest one to the shop tile within
     * StallSearchRadius is shown, so nothing has to be set up per shop. Shops without a stall show the tile.
     */
    UPROPERTY(EditDefaultsOnly, Category = "Shop|Camera")
    TSoftClassPtr<AActor> StallClass = TSoftClassPtr<AActor>(FSoftObjectPath(TEXT("/Game/Props/ShopStall/BP_ShopStall.BP_ShopStall_C")));

    /** How far from the shop tile a stall can be and still belong to it, in cm. */
    UPROPERTY(EditDefaultsOnly, Category = "Shop|Camera", meta = (ClampMin = 0))
    float StallSearchRadius = 900.f;

    /** Seconds the camera takes to fly to the shop. 0 turns the shop camera off. */
    UPROPERTY(EditDefaultsOnly, Category = "Shop|Camera", meta = (ClampMin = 0))
    float CameraBlendTime = 2.f;

    /** Seconds the camera takes to fly back when the shop closes. */
    UPROPERTY(EditDefaultsOnly, Category = "Shop|Camera", meta = (ClampMin = 0))
    float CameraReturnTime = 1.f;
    UInventoryComponent* GetInventory() const;
    UTicketComponent* GetTickets() const;
private:
    UFUNCTION(Client, Reliable)
    void ClientPurchaseResult(bool bSuccess, const FText& Message);

    /**
     * Tells the server this player's shop closed, or could not open, so a turn that waits for it can end
     * (ATurnManager::ShopClosed). The TurnManager ignores it if the turn is not waiting for this player.
     */
    UFUNCTION(Server, Reliable)
    void ServerShopClosed();
    UPROPERTY(Transient)
    TObjectPtr<UChaosShopWidget> ShopWidget;

    /** Flies the view to a camera that frames the shop at ShopTile. Returns false if the camera is off or nothing could be framed. */
    bool StartShopCamera(APlayerController& PC, const AActor* ShopTile);
    /** Puts the shop menu on screen and gives it the mouse and keyboard. */
    void ShowShopWidget();
    FTimerHandle ShowWidgetTimer;

    /**
     * Pauses the camera arm of the view the player had (e.g. their pawn's, which lags behind the pawn), so the
     * flight back ends exactly where it left instead of where the lag has glided to in the meantime.
     */
    void FreezeViewArm(AActor* View);
    /** Lets the paused camera arm follow its pawn again. */
    void UnfreezeViewArm();
    TWeakObjectPtr<USpringArmComponent> FrozenArm;
    FTimerHandle UnfreezeArmTimer;
    /** Flies the view back to where it was before the shop opened. */
    void StopShopCamera();

    TWeakObjectPtr<AShopCamera> ShopCamera;
    /** What the player looked through before the shop, e.g. their pawn or the slot machine camera. */
    TWeakObjectPtr<AActor> ViewBeforeShop;
    bool bPreviousMouseCursor = false;
};
