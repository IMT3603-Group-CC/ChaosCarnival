#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerMovement.generated.h"

class ATurnManager;
class UCharacterMovementComponent;

/** Fires when the player starts moving. Steps is how many tiles the path is (can be fewer than asked at a dead end). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerMoveStarted, int32, Steps);
/** Fires every time the player lands on a tile along the path. StepsLeft is 0 on the final tile. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnPlayerTileReached, AActor*, Tile, int32, StepsLeft);
/** Fires when the player has reached the last tile of the move. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerMoveFinished, AActor*, LandedTile);

/**
 * Moves a player model across the board, one tile at a time.
 *
 * Put this on each player model and give each one its own PlayerIndex. It listens to the TurnManager's
 * OnMoveRequested, which fires after the player picks a value from the slot machine. When the index matches,
 * it hops the model that many tiles along the board, then calls TurnManager->OnMovementFinished().
 *
 * Tiles are linked by the AdjacentSpaces array on BP_Tile. At a fork the first tile in that array is taken,
 * and the tile the player just came from is never chosen, so linking tiles both ways is fine.
 */
UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UPlayerMovement : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerMovement();

	/**
	 * Moves the player the given number of tiles forward from the current tile.
	 * @param Steps How many tiles to move (must be positive)
	 * @return false if already moving, Steps is not positive, there is no current tile, or no tile to move to
	 */
	UFUNCTION(BlueprintCallable, Category="Player Movement")
	bool MoveSteps(int32 Steps);

	/** Puts the player on the given tile instantly, without firing any movement events. */
	UFUNCTION(BlueprintCallable, Category="Player Movement")
	void TeleportToTile(AActor* Tile);

	/** True while the player is hopping between tiles. */
	UFUNCTION(BlueprintPure, Category="Player Movement")
	bool IsMoving() const { return bIsMoving; }

	/** The tile the player is standing on (or last stood on while moving). */
	UFUNCTION(BlueprintPure, Category="Player Movement")
	AActor* GetCurrentTile() const { return CurrentTile.Get(); }

	/** Which player this model belongs to (matches the TurnManager's player index). */
	UFUNCTION(BlueprintPure, Category="Player Movement")
	int32 GetPlayerIndex() const { return PlayerIndex; }

	/** The tiles reachable from Tile, read from its AdjacentTilesPropertyName array. */
	UFUNCTION(BlueprintPure, Category="Player Movement")
	TArray<AActor*> GetAdjacentTiles(const AActor* Tile) const;

	UPROPERTY(BlueprintAssignable, Category="Player Movement")
	FOnPlayerMoveStarted OnMoveStarted;

	UPROPERTY(BlueprintAssignable, Category="Player Movement")
	FOnPlayerTileReached OnTileReached;

	UPROPERTY(BlueprintAssignable, Category="Player Movement")
	FOnPlayerMoveFinished OnMoveFinished;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Which player this model belongs to. Only moves requested for this index move this model. */
	UPROPERTY(EditAnywhere, Category="Player Movement", meta=(ClampMin="0"))
	int32 PlayerIndex = 0;

	/** Turn manager to listen to. Leave empty to use the first one found in the level. */
	UPROPERTY(EditInstanceOnly, Category="Player Movement")
	TObjectPtr<ATurnManager> TurnManager;

	/** Tile the player starts on. Leave empty to start on the tile closest to the model. */
	UPROPERTY(EditInstanceOnly, Category="Player Movement")
	TObjectPtr<AActor> StartTile;

	/** Name of the array variable on the tile Blueprint that lists the tiles you can move to next. */
	UPROPERTY(EditAnywhere, Category="Player Movement|Board")
	FName AdjacentTilesPropertyName = TEXT("AdjacentSpaces");

	/** Seconds one hop from a tile to the next takes. */
	UPROPERTY(EditAnywhere, Category="Player Movement|Animation", meta=(ClampMin="0.01"))
	float HopDuration = 0.35f;

	/** How high the model jumps on each hop, in cm. 0 slides along the ground. */
	UPROPERTY(EditAnywhere, Category="Player Movement|Animation", meta=(ClampMin="0"))
	float HopHeight = 60.f;

	/** Seconds the model rests on each tile it passes before the next hop. */
	UPROPERTY(EditAnywhere, Category="Player Movement|Animation", meta=(ClampMin="0"))
	float PauseOnTile = 0.1f;

	/** Turn the model to face the tile it is hopping to. */
	UPROPERTY(EditAnywhere, Category="Player Movement|Animation")
	bool bFaceMoveDirection = true;

	/** Added to the spot the model stands on, e.g. to fix a model that floats or sinks into the tile. */
	UPROPERTY(EditAnywhere, Category="Player Movement|Animation")
	FVector StandOffset = FVector::ZeroVector;

private:
	UFUNCTION()
	void HandleMoveRequested(int32 RequestedPlayerIndex, int32 Steps);

	/** Builds the list of tiles to hop through, following AdjacentSpaces and never stepping straight back. */
	TArray<AActor*> BuildPath(int32 Steps) const;
	/** The tile closest to the owner, or null if the level has no tiles. */
	AActor* FindNearestTile() const;
	/** Where the owner's root should be to stand on top of Tile. */
	FVector GetStandLocation(const AActor* Tile) const;

	void StartNextHop();
	void ArriveAtTile();
	void FinishMove();

	TWeakObjectPtr<AActor> CurrentTile;
	TWeakObjectPtr<AActor> PreviousTile;     // tile the player came from, so forks never lead back
	TArray<TWeakObjectPtr<AActor>> Path;     // tiles still to hop to, in order

	bool bIsMoving = false;
	bool bReportToTurnManager = false;       // true when the current move was requested by the turn manager
	FVector HopStart = FVector::ZeroVector;
	FVector HopEnd = FVector::ZeroVector;
	float HopElapsed = 0.f;
	float PauseRemaining = 0.f;

	/** Character movement is switched off while hopping so it doesn't fight the hop with gravity. */
	TWeakObjectPtr<UCharacterMovementComponent> CharacterMovement;
	uint8 SavedMovementMode = 0;
};
