// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemUseComponent.generated.h"

class UInventoryComponent;
class UItemDefinition;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnItemUsed, AActor*, User, UItemDefinition*, Item, AActor*, Target);

/**
 * Lets a player use items from the UInventoryComponent on the same actor. Using an item removes one from the
 * inventory and broadcasts OnItemUsed. The systems that own each effect (movement, health, tickets, tiles) listen
 * to it and apply the effect. Items are only used on the server.
 */
UCLASS(ClassGroup = (Inventory), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UItemUseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UItemUseComponent();

	/**
	 * Uses one of Item. Weapons need an opponent as Target, traps need the place to put them (e.g. a tile), and
	 * utilities always target the user. Returns false (and uses nothing) if the item is not owned or Target is invalid.
	 */
	UFUNCTION(BlueprintCallable, Category = "Item Use")
	bool UseItem(UItemDefinition* Item, AActor* Target = nullptr);

	/** Returns true if UseItem would succeed, e.g. to enable a "Use" button. */
	UFUNCTION(BlueprintPure, Category = "Item Use")
	bool CanUseItem(const UItemDefinition* Item, const AActor* Target = nullptr) const;

	/** Called on the server after an item is used. Bind to this to apply the item's effect. */
	UPROPERTY(BlueprintAssignable, Category = "Item Use")
	FOnItemUsed OnItemUsed;

private:
	UInventoryComponent* GetInventory() const;
};
