#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShopTile.generated.h"

// Forward Declaration: Tells C++ the teammate's item class exists without needing their file
// class UItemDefinition;
class UItemDefinition;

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
class CHAOSCARNIVAL_API AShopTile : public AActor // Remember: we will change AActor to ABoardTile after the merge
{
	GENERATED_BODY()

public:
	AShopTile();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop Setup")

	TArray<FTempShopItem> AvailableItems;

	// Holds the teammate's Data Assets (Weapons, Traps, Utility)
	//UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop Setup")
	//TArray<FString> AvailableItems;

	// The trigger event to open the UI when a player lands here
	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Events")
	void OpenShopInterface();

	UFUNCTION(BlueprintCallable, Category = "Shop System")
	bool PurchaseItem(class APlayerController* Buyer, FString ItemName, int32 ItemPrice);
};