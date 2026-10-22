#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShopTransactionComponent.generated.h"

UCLASS(ClassGroup = (Shop), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UShopTransactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShopTransactionComponent();


	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Shop Transaction")
	void Server_AttemptPurchase(const FString& ItemName, int32 ItemPrice);
};