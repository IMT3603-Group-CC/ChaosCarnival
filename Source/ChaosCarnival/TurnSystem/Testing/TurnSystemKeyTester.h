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
// A normal turn is 1 -> 2 -> 3 -> 4 -> 5.
//   1  Skip item              (ItemChoice    -> ReadyForSlot)
//   2  Activate slot          (ReadyForSlot  -> WaitingForSlotResult)
//   3  Slot result, 1-7 steps (WaitingForSlotResult -> Moving)
//      Blocked when a slot machine is connected to the TurnManager:
//      click a value in the slot machine's prompt instead.
//   4  Movement finished      (Moving        -> ResolvingTile)
//   5  Tile resolved          (ResolvingTile -> next player's ItemChoice, or GameOver)
// Item path instead of 1:
//   6  Use item               (ItemChoice    -> UsingItem)
//   7  Item use finished      (UsingItem     -> ReadyForSlot)
// Extra:
//   8  Wrong player tries to skip (should be rejected)
//   9  Play a whole turn at once. With a slot machine connected it skips the item and spins,
//      and the turn finishes by itself after you click a value.
//   0  Kill the active player (health to 0). The turn passes on, and the game ends when one player is left.
//   H  Hurt the active player. At 0 health they die, just like pressing 0.
// Every player's health is shown on screen. When playing with one window, empty player slots
// are filled with test players, so players 2, 3 and 4 have health to damage too.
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
	// Leave empty to use the first TurnManager found in the level.
	UPROPERTY(EditAnywhere, Category = "Turn Test")
	TObjectPtr<ATurnManager> TurnManager;

	// Show the current turn state and the key list on screen.
	UPROPERTY(EditAnywhere, Category = "Turn Test")
	bool bShowStatusOnScreen = true;

	// Damage dealt to the active player by the H key.
	UPROPERTY(EditAnywhere, Category = "Turn Test", meta = (ClampMin = "1"))
	int32 TestDamageAmount = 25;

	// When playing with one window, add test players until the TurnManager's PlayerCount is reached.
	UPROPERTY(EditAnywhere, Category = "Turn Test")
	bool bAddTestPlayers = true;

	UFUNCTION()
	void HandleSlotRequested(int32 PlayerIndex);

	UFUNCTION()
	void HandleGameOver();

	UFUNCTION()
	void HandleMoveRequested(int32 PlayerIndex, int32 Steps);

	// Set by key 9 when a slot machine is connected: finish the turn as soon as the slot result arrives.
	bool bFinishTurnAfterMove = false;

	void HandleKeys(APlayerController* PlayerController);

	// Fills empty player slots with test players (single window only).
	void AddTestPlayers();

	// Deals TestDamageAmount to the active player and reports what happened.
	void HurtActivePlayer();

	// The health of the player at this turn index, or null if there is no such player.
	UHealthComponent* GetPlayerHealth(int32 PlayerIndex) const;

	// Runs an action and reports on screen whether the TurnManager accepted it.
	void RunAction(const FString& Label, TFunctionRef<void()> Action, bool bShouldBeRejected = false);

	void ShowStatus() const;
	void ShowMessage(const FString& Message, const FColor& Color = FColor::White, float Seconds = 4.f) const;
};
