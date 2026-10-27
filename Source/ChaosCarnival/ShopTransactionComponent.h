#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShopTransactionComponent.generated.h"

class UItemDefinition;

UCLASS(ClassGroup = (Shop), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UShopTransactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShopTransactionComponent();


	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Shop")
	void Server_AttemptPurchase(UItemDefinition* Item, int32 Price);
};