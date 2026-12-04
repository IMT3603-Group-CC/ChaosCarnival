#pragma once

#include "CoreMinimal.h"
#include "MinigameTypes.generated.h"

class AChaosCarnivalPlayerState;

/**
 * How one player did in a minigame.
 */
USTRUCT(BlueprintType)
struct FMinigameResult
{
	GENERATED_BODY()

	/** The player this result is for. */
	UPROPERTY(BlueprintReadOnly, Category = "Minigame")
	TObjectPtr<AChaosCarnivalPlayerState> Player;

	/** The player's score when the minigame finished. */
	UPROPERTY(BlueprintReadOnly, Category = "Minigame")
	float Score = 0.f;

	/** False if the player never got a score, for example if they didn't finish a race. */
	UPROPERTY(BlueprintReadOnly, Category = "Minigame")
	bool bHasScore = false;

	/** 1 for first place. Tied players share a placement (1, 1, 3). */
	UPROPERTY(BlueprintReadOnly, Category = "Minigame")
	int32 Placement = 0;
};

/**
 * What a player gets for a placement in a minigame.
 */
USTRUCT(BlueprintType)
struct FMinigameReward
{
	GENERATED_BODY()

	/** Tickets to give. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minigame", meta = (ClampMin = "0"))
	int32 Tickets = 0;

	/** Joker Cards to give. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minigame", meta = (ClampMin = "0"))
	int32 JokerCards = 0;
};

/** Snapshot sent to the result screen so each client can resolve the portrait locally. */
USTRUCT()
struct FMinigameStanding
{
	GENERATED_BODY()

	UPROPERTY()
	FString PlayerName;

	UPROPERTY()
	int32 CharacterIndex = INDEX_NONE;

	UPROPERTY()
	int32 Placement = 0;

	UPROPERTY()
	FMinigameReward Reward;
};
