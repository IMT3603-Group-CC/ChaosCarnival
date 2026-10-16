#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TurnManager.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FSlotRequested,
	int32,
	PlayerIndex
);

// Phases a player can be in during their turn. 
// This is used to determine what actions are allowed.
UENUM(BlueprintType)
enum class ETurnPhase : uint8
{
	NotStarted,     // No turn has started yet
	ItemChoice,     // The active player can use an item or skip
	UsingItem,       // Waiting for the item to finish being used
	ReadyForSlot,     // The active player is ready for the slot machine to roll
	WaitingForSlotResult, // Waiting for the movement slot machine to return how many spaces to move
	Moving,         // Waiting for the player to finish moving across the board
	ResolvingTile   // Waiting for the landing tiles effect to finish eg give ticket or whatever.
};


UCLASS()
class CHAOSCARNIVAL_API ATurnManager : public AActor
{
	GENERATED_BODY()

public:
	ATurnManager();

	bool IsActivePlayer(int32 PlayerIndex) const;
	
	UFUNCTION(BlueprintCallable, Category="Turn")
	bool SkipItem(int32 PlayerIndex);
	
	UFUNCTION(BlueprintCallable, Category = "Turn")
	bool UseItem(int32 PlayerIndex);

	UFUNCTION(BlueprintCallable, Category = "Turn")
	void OnItemUseFinished();
	
	UFUNCTION(BlueprintCallable, Category = "Turn")
	bool ActivateSlot(int32 PlayerIndex);
	
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FSlotRequested OnSlotRequested;
	
	UFUNCTION(BlueprintCallable, Category = "Turn")
    void OnSlotResult(int32 Steps);
    
    UFUNCTION(BlueprintCallable, Category = "Turn")
    void OnMovementFinished();
    
    UFUNCTION(BlueprintCallable, Category = "Turn")
    void OnTileResolved();

protected:
	virtual void BeginPlay() override;

// Starting values
private:
	void StartTurn();
	void EndTurn();

	int32 PlayerCount = 2;
	int32 ActivePlayerIndex = 0;
	int32 RoundNumber = 1;
	int32 MaxRounds = 3;
	int32 PendingMovementSteps = 0;
	
	UPROPERTY(VisibleAnywhere, Category="Turn")
	ETurnPhase CurrentPhase = ETurnPhase::NotStarted;
};
