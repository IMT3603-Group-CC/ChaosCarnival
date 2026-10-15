#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShopTile.generated.h"

// Forward Declaration: Tells C++ the teammate's item class exists without needing their file
// class UItemDefinition;

UCLASS()
class CHAOSCARNIVAL_API AShopTile : public AActor // Remember: we will change AActor to ABoardTile after the merge
{
	GENERATED_BODY()

public:
	AShopTile();

	// Holds the teammate's Data Assets (Weapons, Traps, Utility)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop Setup")
	TArray<FString> AvailableItems;

	// The trigger event to open the UI when a player lands here
	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Events")
	void OpenShopInterface();
};