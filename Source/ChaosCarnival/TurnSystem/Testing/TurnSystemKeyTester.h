#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/Function.h"
#include "TurnSystemKeyTester.generated.h"

class ATurnManager;
class APlayerController;
class UHealthComponent;

// Test tool: drive the TurnManager with the number keys while playing in the editor.
// Put it in a test level together with a TurnManager and press Play.
//
// Server test controls. A normal turn is 1 -> 2 -> 3 -> automatic board movement -> 5.
//   1  Skip item              (ItemChoice    -> ReadyForSlot)
//   2  Activate slot          (ReadyForSlot  -> WaitingForSlotResult)
//   3  Slot result, 1-7 steps (WaitingForSlotResult -> Moving)
//      Blocked when a slot machine is connected to the TurnManager. Then the active player picks a value
//      in their Slot Choice panel, or press 1-4 here once the reels stop to pick reel 1-4 for them
//      (with the TurnManager's Use Umg Slot Choice off, click a value in the slot machine's prompt instead).
//   4  Shows a reminder that board movement finishes automatically.
//   5  Tile resolved          (ResolvingTile -> next player's ItemChoice, or GameOver)
// Item path instead of 1:
//   6  Use item               (ItemChoice    -> UsingItem)
//   7  Item use finished      (UsingItem     -> ReadyForSlot)
// Extra:
//   8  Wrong player tries to skip (should be rejected)
//   9  Play a whole turn at once. With a slot machine connected it skips the item and spins,
//      and the turn finishes by itself after a value is picked (panel, keys 1-4 here, or the prompt).
//   0  Kill the active player (health to 0). The turn passes on, and the game ends when one player is left.
//   H  Hurt the active player. At 0 health they die, just like pressing 0.
// Turn on Show Status On Screen to see the turn state, every player's health, this key list and what each key did. The turn starts once all players have joined,
// so play with the TurnManager's PlayerCount (Listen Server, 4 players).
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
	friend class FSlotValueChoiceTest;
	bool TryChooseBoardPath(int32 ChoiceIndex);

	// Picks the rolled value of this reel for the active player, through the same check as their own panel.
	bool TryChooseSlotValue(int32 ReelIndex);

	// The number key 1-9 pressed this frame as 0-8, or INDEX_NONE.
	static int32 GetPressedNumberKey(const APlayerController* PlayerController);

	// Leave empty to use the first TurnManager found in the level.
	UPROPERTY(EditAnywhere, Category = "Turn Test")
	TObjectPtr<ATurnManager> TurnManager;

	// Show the current turn state, every player's health, the key list and the tester's messages on screen.
	// Off by default, so the host does not see them; the messages still go to the Output Log.
	UPROPERTY(EditAnywhere, Category = "Turn Test")
	bool bShowStatusOnScreen = false;

	// Damage dealt to the active player by the H key.
	UPROPERTY(EditAnywhere, Category = "Turn Test", meta = (ClampMin = "1"))
	int32 TestDamageAmount = 25;

	UFUNCTION()
	void HandleSlotRequested(int32 PlayerIndex);

	UFUNCTION()
	void HandleGameOver();

	UFUNCTION()
	void HandleMoveRequested(int32 PlayerIndex, int32 Steps);

	// Key 9 resolves the tile on the next tick after C++ movement finishes.
	bool bFinishTurnAfterMove = false;

	void HandleKeys(APlayerController* PlayerController);

	// Deals TestDamageAmount to the active player and reports what happened.
	void HurtActivePlayer();

	// The health of the player at this turn index, or null if there is no such player.
	UHealthComponent* GetPlayerHealth(int32 PlayerIndex) const;

	// Runs an action and reports on screen whether the TurnManager accepted it.
	void RunAction(const FString& Label, TFunctionRef<void()> Action, bool bShouldBeRejected = false);

	void ShowStatus() const;
	void ShowMessage(const FString& Message, const FColor& Color = FColor::White, float Seconds = 4.f) const;
};
