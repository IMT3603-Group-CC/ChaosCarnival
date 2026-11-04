// Copyright Epic Games, Inc. All Rights Reserved.

#include "Inventory/InventoryComponent.h"
#include "GameFramework/Actor.h"
#include "Items/ItemDefinition.h"
#include "Net/UnrealNetwork.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UInventoryComponent, Items);
}

bool UInventoryComponent::AddItem(UItemDefinition* Item, int32 Quantity)
{
	if (!HasAuthority() || !CanAddItem(Item, Quantity))
	{
		return false;
	}

	const int32 Index = FindEntryIndex(Item);
	if (Index != INDEX_NONE)
	{
		Items[Index].Quantity += Quantity;
	}
	else
	{
		FInventoryEntry& Entry = Items.AddDefaulted_GetRef();
		Entry.Item = Item;
		Entry.Quantity = Quantity;
	}

	OnInventoryChanged.Broadcast();
	return true;
}

bool UInventoryComponent::CanAddItem(const UItemDefinition* Item, int32 Quantity) const
{
	if (!Item || Quantity <= 0)
	{
		return false;
	}

	return MaxSlots == 0 || Items.Num() < MaxSlots || FindEntryIndex(Item) != INDEX_NONE;
}

bool UInventoryComponent::RemoveItem(UItemDefinition* Item, int32 Quantity)
{
	if (!Item || Quantity <= 0 || !HasAuthority())
	{
		return false;
	}

	const int32 Index = FindEntryIndex(Item);
	if (Index == INDEX_NONE || Items[Index].Quantity < Quantity)
	{
		return false;
	}

	Items[Index].Quantity -= Quantity;
	if (Items[Index].Quantity == 0)
	{
		Items.RemoveAt(Index);
	}

	OnInventoryChanged.Broadcast();
	return true;
}

bool UInventoryComponent::HasItem(const UItemDefinition* Item, int32 Quantity) const
{
	return GetItemCount(Item) >= Quantity;
}

int32 UInventoryComponent::GetItemCount(const UItemDefinition* Item) const
{
	const int32 Index = FindEntryIndex(Item);
	return Index != INDEX_NONE ? Items[Index].Quantity : 0;
}

void UInventoryComponent::OnRep_Items()
{
	OnInventoryChanged.Broadcast();
}

bool UInventoryComponent::HasAuthority() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}

int32 UInventoryComponent::FindEntryIndex(const UItemDefinition* Item) const
{
	return Items.IndexOfByPredicate([Item](const FInventoryEntry& Entry) { return Entry.Item == Item; });
}
