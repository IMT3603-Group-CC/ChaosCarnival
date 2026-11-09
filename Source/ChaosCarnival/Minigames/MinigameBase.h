#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MinigameBase.generated.h"

class AChaosCarnivalPlayerState;
class APawn;
class USceneComponent;

/**
 * Common functionality shared by every minigame.
 *
 * Each minigame is its own level with one actor of a subclass of this in it (C++ or Blueprint).
 * The minigame is told which players take part through StartMinigame, and sets itself up in OnMinigameStarted.
 *
 * Minigames must not damage players through the HealthComponent on their PlayerState.
 * That health belongs to the board, and dying there eliminates the player from the whole match.
 */
UCLASS(Abstract, Blueprintable)
class CHAOSCARNIVAL_API AMinigameBase : public AActor
{
	GENERATED_BODY()

public:
	AMinigameBase();

	/**
	 * Starts the minigame with the given players.
	 *
	 * @param InPlayers The players taking part
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	void StartMinigame(const TArray<AChaosCarnivalPlayerState*>& InPlayers);

	/** Gets the players taking part in the minigame. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	TArray<AChaosCarnivalPlayerState*> GetPlayers() const;

	/** True while the minigame is being played. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	bool IsRunning() const { return bIsRunning; }

	/** Gets the name shown to players. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FText GetMinigameName() const { return MinigameName; }

	/** Gets the instructions shown to players. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FText GetInstructions() const { return Instructions; }

	/** Gets the pawn players control in this minigame, or nothing to use the GameMode's default pawn. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	TSubclassOf<APawn> GetPawnClass() const { return PawnClass; }

	/**
	 * Gets where a player starts in the minigame.
	 *
	 * @param PlayerIndex The player's position in the player list
	 * @return The spawn point in world space, or a spot in a row next to the minigame if there are not enough spawn points
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	FTransform GetSpawnTransform(int32 PlayerIndex) const;

protected:
	/** Called when the minigame starts. Override it to set up the minigame. */
	UFUNCTION(BlueprintNativeEvent, Category = "Minigame")
	void OnMinigameStarted();
	virtual void OnMinigameStarted_Implementation();

private:
	UPROPERTY(VisibleAnywhere, Category = "Minigame")
	TObjectPtr<USceneComponent> Root;

	/** The name shown to players. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	FText MinigameName;

	/** Explains how to play, shown to players. */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (MultiLine = true))
	FText Instructions;

	/** The pawn players control in this minigame. Leave empty to use the GameMode's default pawn. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	TSubclassOf<APawn> PawnClass;

	/** Where players start, relative to this actor. Drag them in the viewport. */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (MakeEditWidget))
	TArray<FTransform> SpawnPoints;

	/** The players taking part. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Minigame")
	TArray<TObjectPtr<AChaosCarnivalPlayerState>> Players;

	bool bIsRunning = false;
};
