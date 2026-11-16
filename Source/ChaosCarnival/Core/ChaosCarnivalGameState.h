#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "TurnSystem/TurnManager.h"
#include "Movement/SlotMachine/SlotSpinState.h"
#include "ChaosCarnivalGameState.generated.h"

/** @brief Fired when the slot machine's spin state changes, on the server and on every client. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSlotSpinStateChanged, const FSlotSpinState& /*SpinState*/);

/**
 * @brief Fired when the turn phase, the active player or the round changes, on the server and on every client.
 * @param Phase The current turn phase.
 * @param ActivePlayerIndex Board index of the player whose turn it is, or INDEX_NONE while no turn is running.
 * @param RoundNumber The current round, starting at 1. 0 means no TurnManager has reported yet.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnTurnStateChanged,
	ETurnPhase, Phase,
	int32, ActivePlayerIndex,
	int32, RoundNumber
);

/**
 * @brief Match state every machine can read. The TurnManager only exists on the server, so it copies
 * the turn phase, the active player and the round here, and they replicate to all clients.
 *
 * Bind to OnTurnStateChanged (for example from a HUD panel) instead of polling.
 */
UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	/** @brief Gets the current turn phase. */
	UFUNCTION(BlueprintPure, Category="Turn")
	ETurnPhase GetTurnPhase() const { return TurnPhase; }

	/** @brief Gets the board index of the player whose turn it is, or INDEX_NONE while no turn is running. */
	UFUNCTION(BlueprintPure, Category="Turn")
	int32 GetActivePlayerIndex() const { return ActivePlayerIndex; }

	/** @brief Gets the current round, starting at 1. 0 means no TurnManager has reported yet. */
	UFUNCTION(BlueprintPure, Category="Turn")
	int32 GetRoundNumber() const { return RoundNumber; }

	/**
	 * @brief Server only: stores the turn state and sends it to every client.
	 * Does nothing if the values are unchanged. Called by the TurnManager.
	 * @param NewPhase The current turn phase.
	 * @param NewActivePlayerIndex Board index of the active player, or INDEX_NONE.
	 * @param NewRoundNumber The current round.
	 */
	void SetTurnState(ETurnPhase NewPhase, int32 NewActivePlayerIndex, int32 NewRoundNumber);

	/** @brief Fired once per change of the turn state, on the server and on every client. */
	UPROPERTY(BlueprintAssignable, Category="Turn")
	FOnTurnStateChanged OnTurnStateChanged;

	/**
	 * @brief Server only: stores the slot machine's spin state and sends it to every client.
	 * Called by USlotMachineMechanic when it spins, stops and when a value is chosen.
	 */
	void SetSlotSpinState(const FSlotSpinState& NewState);

	/** @brief The slot machine's last spin (SpinId 0 before the first one). Late joiners read it to show the result. */
	UFUNCTION(BlueprintPure, Category="Slot Machine")
	const FSlotSpinState& GetSlotSpinState() const { return SlotSpinState; }

	/** @brief Fired when the spin state changes, on the server and on every client. The slot machine animates from it. */
	FOnSlotSpinStateChanged OnSlotSpinStateChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/**
	 * @brief The slot machine's last spin. Lives here rather than on the slot machine because the game state
	 * always replicates to every client (also late joiners), while the slot machine is a non-replicated level actor.
	 */
	UPROPERTY(ReplicatedUsing=OnRep_SlotSpinState)
	FSlotSpinState SlotSpinState;

	UFUNCTION()
	void OnRep_SlotSpinState();

	/** @brief The current turn phase. */
	UPROPERTY(ReplicatedUsing=OnRep_TurnState, BlueprintReadOnly, Category="Turn", meta=(AllowPrivateAccess="true"))
	ETurnPhase TurnPhase = ETurnPhase::NotStarted;

	/** @brief Board index of the player whose turn it is, or INDEX_NONE while no turn is running. */
	UPROPERTY(ReplicatedUsing=OnRep_TurnState, BlueprintReadOnly, Category="Turn", meta=(AllowPrivateAccess="true"))
	int32 ActivePlayerIndex = INDEX_NONE;

	/** @brief The current round, starting at 1. 0 means no TurnManager has reported yet. */
	UPROPERTY(ReplicatedUsing=OnRep_TurnState, BlueprintReadOnly, Category="Turn", meta=(AllowPrivateAccess="true"))
	int32 RoundNumber = 0;

	/** @brief Shared by all three properties. */
	UFUNCTION()
	void OnRep_TurnState();

	/**
	 * @brief Fires OnTurnStateChanged if the state differs from the last one it was fired with.
	 * A network update sets all changed properties before any OnRep runs, so the first OnRep
	 * broadcasts the whole new state and the others in the same update find nothing new.
	 */
	void BroadcastIfChanged();

	/** @brief The state OnTurnStateChanged was last fired with. */
	ETurnPhase BroadcastPhase = ETurnPhase::NotStarted;
	int32 BroadcastActivePlayerIndex = INDEX_NONE;
	int32 BroadcastRoundNumber = 0;
};
