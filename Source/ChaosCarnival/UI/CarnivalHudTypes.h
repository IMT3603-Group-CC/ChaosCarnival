#pragma once

#include "CoreMinimal.h"
#include "CarnivalHudTypes.generated.h"

/**
 * @brief Everything one player card on the HUD shows.
 *
 * Filled by UCarnivalHudWidget::GatherPlayerData() and passed to
 * UPlayerCardWidget::SetPlayerData(). Compared with operator== so the HUD
 * only updates cards whose values actually changed.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FCarnivalHudPlayerData
{
	GENERATED_BODY()

	/** @brief Server-assigned player ID (APlayerState::GetPlayerId). */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	int32 PlayerId = INDEX_NONE;

	/** @brief Display name, e.g. "Player 1". */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	FString PlayerName;

	/** @brief Up to two uppercase letters made from the name, e.g. "P1". Shown while the card has no portrait. */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	FString Initials;

	/**
	 * @brief The player's character (AChaosCarnivalPlayerState::GetCharacterIndex): an index into
	 * Project Settings > Chaos Carnival > Player Characters. INDEX_NONE until the server gives them one.
	 */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	int32 CharacterIndex = INDEX_NONE;

	/** @brief Current health. 100 if the player has no HealthComponent. */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	int32 Health = 100;

	/** @brief Maximum health. 100 if the player has no HealthComponent. */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	int32 MaxHealth = 100;

	UPROPERTY(BlueprintReadOnly, Category="HUD")
	int32 Tickets = 0;

	UPROPERTY(BlueprintReadOnly, Category="HUD")
	int32 Jokers = 0;

	/** @brief HealthComponent reports the player as dead. */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	bool bDead = false;

	/** @brief Player was eliminated and is now a spectator (TurnManager::EliminatePlayer). */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	bool bEliminated = false;

	/** @brief It is currently this player's turn. */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	bool bActiveTurn = false;

	/** @brief Player skips their next turn. Always false for now (TODO: skipped turns once they exist). */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	bool bSkipped = false;

	/** @brief This card belongs to the player who owns the HUD. */
	UPROPERTY(BlueprintReadOnly, Category="HUD")
	bool bIsLocal = false;

	bool operator==(const FCarnivalHudPlayerData& Other) const;
	bool operator!=(const FCarnivalHudPlayerData& Other) const { return !(*this == Other); }

	/**
	 * @brief Builds the initials shown on the avatar.
	 * First letter of each word, at most 2 characters, uppercase: "Player 1" -> "P1".
	 * @return "?" if the name has no words.
	 */
	static FString MakeInitials(const FString& Name);
};
