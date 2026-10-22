// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InventoryComponent.generated.h"

class UItemDefinition;

/** One stack of an item in the inventory. */
USTRUCT(BlueprintType)
struct FInventoryEntry
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UItemDefinition> Item = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	int32 Quantity = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryChanged);

/**
 * Holds the items a player owns. Add it to the player character (or PlayerState) in Blueprint.
 * Items of the same type stack into one entry. Changes are only made on the server.
 */
UCLASS(ClassGroup = (Inventory), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInventoryComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Adds Quantity of Item. Returns false if the inventory is full or the input is invalid. */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool AddItem(UItemDefinition* Item, int32 Quantity = 1);

	/** Returns true if AddItem would succeed. Check this before charging for an item, e.g. in the shop. */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool CanAddItem(const UItemDefinition* Item, int32 Quantity = 1) const;

	/** Removes Quantity of Item. Returns false (and removes nothing) if there are not enough. */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool RemoveItem(UItemDefinition* Item, int32 Quantity = 1);

	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool HasItem(const UItemDefinition* Item, int32 Quantity = 1) const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetItemCount(const UItemDefinition* Item) const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	const TArray<FInventoryEntry>& GetItems() const { return Items; }

	/** Called whenever items are added or removed, on both server and clients. */
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnInventoryChanged OnInventoryChanged;

	/** Maximum number of different items (stacks). 0 means unlimited. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inventory", meta = (ClampMin = 0))
	int32 MaxSlots = 0;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Items)
	TArray<FInventoryEntry> Items;

	UFUNCTION()
	void OnRep_Items();

	bool HasAuthority() const;
	int32 FindEntryIndex(const UItemDefinition* Item) const;
};
