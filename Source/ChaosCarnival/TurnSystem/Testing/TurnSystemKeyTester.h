#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/Function.h"
#include "TurnSystemKeyTester.generated.h"

class ATurnManager;
class APlayerController;

// Test tool: drive the TurnManager with the number keys while playing in the editor.
// Put it in a test level together with a TurnManager and press Play.
//
// Server test controls. A normal turn is 1 -> 2 -> 3 -> automatic board movement -> 5.
//   1  Skip item              (ItemChoice    -> ReadyForSlot)
//   2  Activate slot          (ReadyForSlot  -> WaitingForSlotResult)
//   3  Slot result, 1-7 steps (WaitingForSlotResult -> Moving)
//      Blocked when a slot machine is connected to the TurnManager:
//      click a value in the slot machine's prompt instead.
//   4  Shows a reminder that board movement finishes automatically.
//   5  Tile resolved          (ResolvingTile -> next player's ItemChoice, or GameOver)
// Item path instead of 1:
//   6  Use item               (ItemChoice    -> UsingItem)
//   7  Item use finished      (UsingItem     -> ReadyForSlot)
// Extra:
//   8  Wrong player tries to skip (should be rejected)
//   9  Play a whole turn at once. With a slot machine connected it skips the item and spins,
//      and the turn finishes by itself after you click a value.
UCLASS()
class CHAOSCARNIVAL_API ATurnSystemKeyTester : public AActor
{
	GENERATED_BODY()

public:
	ATurnSystemKeyTester();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	friend class FBoardTileMovementTest;
	bool TryChooseBoardPath(int32 ChoiceIndex);

	// Leave empty to use the first TurnManager found in the level.
	UPROPERTY(EditAnywhere, Category = "Turn Test")
	TObjectPtr<ATurnManager> TurnManager;

	// Show the current turn state and the key list on screen.
	UPROPERTY(EditAnywhere, Category = "Turn Test")
	bool bShowStatusOnScreen = true;

	UFUNCTION()
	void HandleSlotRequested(int32 PlayerIndex);

	UFUNCTION()
	void HandleGameOver();

	UFUNCTION()
	void HandleMoveRequested(int32 PlayerIndex, int32 Steps);

	// Key 9 resolves the tile on the next tick after C++ movement finishes.
	bool bFinishTurnAfterMove = false;

	void HandleKeys(APlayerController* PlayerController);

	// Runs an action and reports on screen whether the TurnManager accepted it.
	void RunAction(const FString& Label, TFunctionRef<void()> Action, bool bShouldBeRejected = false);

	void ShowStatus() const;
	void ShowMessage(const FString& Message, const FColor& Color = FColor::White, float Seconds = 4.f) const;
};
