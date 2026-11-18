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
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Shop Events")
    void OpenShopInterface();
    UFUNCTION(BlueprintCallable, Category = "Shop System")
    bool PurchaseItem(class APlayerController* Buyer, FString ItemName, int32 ItemPrice);
private:
    void PopulateCatalog();
};
