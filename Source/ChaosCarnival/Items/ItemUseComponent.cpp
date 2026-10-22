// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/ItemUseComponent.h"
#include "GameFramework/Actor.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemDefinition.h"

UItemUseComponent::UItemUseComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UItemUseComponent::UseItem(UItemDefinition* Item, AActor* Target)
{
	AActor* User = GetOwner();
	if (!User || !User->HasAuthority() || !CanUseItem(Item, Target))
	{
		return false;
	}

	if (Item->Type == EItemType::Utility)
	{
		Target = User;
	}

	if (!GetInventory()->RemoveItem(Item, 1))
	{
		return false;
	}

	OnItemUsed.Broadcast(User, Item, Target);
	return true;
}

bool UItemUseComponent::CanUseItem(const UItemDefinition* Item, const AActor* Target) const
{
	const UInventoryComponent* Inventory = GetInventory();
	if (!Item || !Inventory || !Inventory->HasItem(Item))
	{
		return false;
	}

	switch (Item->Type)
	{
	case EItemType::Weapon:
		return Target && Target != GetOwner();
	case EItemType::Trap:
		return Target != nullptr;
	default:
		return true;
	}
}

UInventoryComponent* UItemUseComponent::GetInventory() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<UInventoryComponent>() : nullptr;
}
