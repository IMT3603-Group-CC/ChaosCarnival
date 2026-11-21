#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShopTile.generated.h"

class UItemDefinition;

// Keep the original type and field names so existing Blueprint item rows still work.
USTRUCT(BlueprintType)
struct FTempShopItem
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
    FString ItemName = "Unknown Item";
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
    int32 Price = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
    UItemDefinition* ItemAsset = nullptr;
};

UCLASS()
class CHAOSCARNIVAL_API AShopTile : public AActor
{
    GENERATED_BODY()
public:
    AShopTile();
    virtual void PostInitializeComponents() override;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop Setup")
    TArray<FTempShopItem> AvailableItems;
    /** Opens the native shop for this machine's own player. */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Shop Events")
    void OpenShopInterface();
    /** Opens the native shop on Player's own machine. Call it on the server or on that player's machine. */
    UFUNCTION(BlueprintCallable, Category = "Shop Events")
    void OpenShopFor(class APlayerController* Player);
    /**
     * Buys the catalog item called ItemName for Buyer. ItemPrice is ignored; the catalog price is used.
     * On the server this buys right away and returns whether it worked. On the buyer's own client it asks
     * the server and returns true when the request was sent; the result comes through the shop's OnPurchaseResult.
     */
    UFUNCTION(BlueprintCallable, Category = "Shop System")
    bool PurchaseItem(class APlayerController* Buyer, FString ItemName, int32 ItemPrice);
private:
    void PopulateCatalog();
};
