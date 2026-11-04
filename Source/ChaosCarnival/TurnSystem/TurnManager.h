#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TurnManager.generated.h"

class USlotMachineMechanic;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FSlotRequested,
	int32,
	PlayerIndex
);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGameOver);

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
	ResolvingTile,   // Waiting for the landing tiles effect to finish eg give ticket or whatever.
	GameOver        // The game has ended, no more turns can be taken
};

// Sent when a new turn starts. PlayerIndex is 0-based (0 = Player 1).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTurnStarted,
	int32,
	PlayerIndex,
	int32,
	RoundNumber
);

// Sent every time the turn phase changes.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FPhaseChanged,
	ETurnPhase,
	NewPhase
);

// Sent when the active player should move. The movement system listens for this
// and calls OnMovementFinished() when the player has finished moving.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FMoveRequested,
	int32,
	PlayerIndex,
	int32,
	Steps
);


UCLASS()
class CHAOSCARNIVAL_API ATurnManager : public AActor
{
	GENERATED_BODY()

public:
	ATurnManager();

	UFUNCTION(BlueprintCallable, Category = "Turn")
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
	
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FGameOver OnGameOver;

	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FTurnStarted OnTurnStarted;

	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FPhaseChanged OnPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FMoveRequested OnMoveRequested;
	
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool isGameOver() const { return CurrentPhase == ETurnPhase::GameOver; }

	// Read-only access to the turn state, for UI and test tools.
	UFUNCTION(BlueprintPure, Category = "Turn")
	ETurnPhase GetCurrentPhase() const { return CurrentPhase; }

	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetActivePlayerIndex() const { return ActivePlayerIndex; }

	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetRoundNumber() const { return RoundNumber; }

	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetMaxRounds() const { return MaxRounds; }

	UFUNCTION(BlueprintPure, Category = "Turn")
	int32 GetPlayerCount() const { return PlayerCount; }

	// True when a slot machine is connected. ActivateSlot then spins it, and the value the player picks becomes the slot result.
	UFUNCTION(BlueprintPure, Category = "Turn")
	bool HasSlotMachine() const;

protected:
	virtual void BeginPlay() override;

	// Starting values
private:
	void StartTurn();
	void EndTurn();
	void EndGame();
	void SetPhase(ETurnPhase NewPhase);
	
	UFUNCTION()
	void HandleMoveChosen(int32 MoveAmount);

	// Slot machine actor in the level. Leave empty to give slot results by hand (TurnSystemKeyTester).
	UPROPERTY(EditAnywhere, Category = "Turn")
	TObjectPtr<AActor> SlotMachineActor;

	UPROPERTY(Transient)
	TObjectPtr<USlotMachineMechanic> SlotMachine;

	UPROPERTY(EditAnywhere, Category = "Turn")
	int32 PlayerCount = 2;

	UPROPERTY(EditAnywhere, Category = "Turn")
	int32 MaxRounds = 2;

	int32 ActivePlayerIndex = 0;
	int32 RoundNumber = 1;
	int32 PendingMovementSteps = 0;
	
	UPROPERTY(VisibleAnywhere, Category="Turn")
	ETurnPhase CurrentPhase = ETurnPhase::NotStarted;
};
