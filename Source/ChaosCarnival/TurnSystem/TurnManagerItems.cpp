#include "TurnManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Items/ItemDefinition.h"
#include "Items/ItemUseComponent.h"

/**
 * Uses an item for the specified player.
 * @param PlayerIndex The index of the player using the item
 * @return True if the item was used successfully
 */
bool ATurnManager::UseItem(int32 PlayerIndex)
{
	if (GetNetMode() == NM_Client) return false;
	// Check if the player is active
	if (!IsActivePlayer(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Item use rejected: Player %d is not active."),
			PlayerIndex + 1
		);

		return false;
	}
	
	// Check if the current phase is item choice
	if (CurrentPhase != ETurnPhase::ItemChoice)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Item use rejected: Not in the item-choice phase.")
		);

		return false;
	}

	//TODO: Actually use the item here. For now, we just wait for OnItemUseFinished to be called.
	//TODO: Let the player choose which player to attack. Eliminated players (IsPlayerEliminated) can't be chosen.
	//TODO: Damage the chosen player with HealthComponent->ApplyDamage(). Set InstigatorPlayer to the attacker. Death and elimination are handled by HandlePlayerDied.
	
	// Update the current phase to using item
	SetPhase(ETurnPhase::UsingItem);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d is using an item. Waiting for item use to finish."),
		PlayerIndex + 1
	);

	return true;
}

/**
 * Uses one of the active player's items on a target the server checks, then moves on to the slot machine.
 */
bool ATurnManager::UseInventoryItem(int32 PlayerIndex, UItemDefinition* Item, AActor* Target)
{
	if (GetNetMode() == NM_Client) return false;
	if (!IsActivePlayer(PlayerIndex) || CurrentPhase != ETurnPhase::ItemChoice || !IsValid(Item))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Item use rejected: Player %d is not active, it is not the item-choice phase, or there is no item."),
			PlayerIndex + 1
		);

		return false;
	}

	APlayerController* PC = RegisteredPlayers.IsValidIndex(PlayerIndex) ? RegisteredPlayers[PlayerIndex].Get() : nullptr;
	UItemUseComponent* ItemUse = IsValid(PC) ? PC->FindComponentByClass<UItemUseComponent>() : nullptr;
	if (!ItemUse)
	{
		UE_LOG(LogTemp, Error, TEXT("Item use rejected: Player %d's controller has no ItemUseComponent."), PlayerIndex + 1);
		return false;
	}

	// The server picks the target, so a client can't put a trap somewhere else or attack itself.
	AActor* ItemTarget = nullptr;
	if (Item->Type == EItemType::Weapon)
	{
		int32 TargetIndex = INDEX_NONE;
		for (int32 Index = 0; Index < RegisteredPlayers.Num(); ++Index)
		{
			if (IsValid(Target) && GetBoardPlayerState(Index) == Target)
			{
				TargetIndex = Index;
				break;
			}
		}
		if (TargetIndex == INDEX_NONE || TargetIndex == PlayerIndex || IsPlayerEliminated(TargetIndex))
		{
			UE_LOG(LogTemp, Warning, TEXT("Item use rejected: a weapon needs a rival who is still in the match."));
			return false;
		}
		ItemTarget = Target;
	}
	else if (Item->Type == EItemType::Trap)
	{
		// Traps go on the tile the user is standing on.
		const AChaosCarnivalPlayerState* PS = GetBoardPlayerState(PlayerIndex);
		ItemTarget = PS ? PS->CurrentTile.Get() : nullptr;
		if (!IsValid(ItemTarget))
		{
			UE_LOG(LogTemp, Warning, TEXT("Item use rejected: Player %d is not on a tile to put the trap on."), PlayerIndex + 1);
			return false;
		}
		if (HasTrap(ItemTarget))
		{
			UE_LOG(LogTemp, Warning, TEXT("Item use rejected: there is already a trap on %s."), *ItemTarget->GetName());
			return false;
		}
	}

	// Removes the item and fires OnItemUsed. Rejects items the player doesn't have.
	if (!ItemUse->UseItem(Item, ItemTarget))
	{
		UE_LOG(LogTemp, Warning, TEXT("Item use rejected: Player %d can't use %s."), PlayerIndex + 1, *Item->Name.ToString());
		return false;
	}

	SetPhase(ETurnPhase::UsingItem);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d used %s on %s."),
		PlayerIndex + 1,
		*Item->Name.ToString(),
		ItemTarget ? *ItemTarget->GetName() : TEXT("themselves")
	);

	ApplyItemEffect(PlayerIndex, Item, ItemTarget);

	// A hit can knock out the last rival and end the match, so only move on if the turn is still here.
	if (CurrentPhase == ETurnPhase::UsingItem)
	{
		OnItemUseFinished();
	}
	return true;
}

/**
 * Called when the item use is finished, transitioning to the ready-for-slot phase.
 */
void ATurnManager::OnItemUseFinished()
{
	if (GetNetMode() == NM_Client) return;
	// Check if the current phase is using item
	if (CurrentPhase != ETurnPhase::UsingItem)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Item use finish rejected: Not in the using-item phase.")
		);

		return;
	}

	// Update the current phase to waiting for slot result
	SetPhase(ETurnPhase::ReadyForSlot);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d finished using an item. Waiting for slot machine result."),
		ActivePlayerIndex + 1
	);
}

/**
 * Skips the item use for the specified player.
 * @param PlayerIndex The index of the player skipping the item use
 * @return True if the skip was successful
 */
bool ATurnManager::SkipItem(int32 PlayerIndex)
{
	if (GetNetMode() == NM_Client) return false;
	// Check if the player is active
	if (!IsActivePlayer(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Skip rejected: Player %d is not active."),
			PlayerIndex + 1
		);

		return false;
	}
	
	// Check if the current phase is item choice
	if (CurrentPhase != ETurnPhase::ItemChoice)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Skip rejected: Not in the item-choice phase.")
		);

		return false;
	}

	// Update the current phase to waiting for slot result
	SetPhase(ETurnPhase::ReadyForSlot);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d skipped item use. Waiting for slot machine result."),
		PlayerIndex + 1
	);

	return true;
}
