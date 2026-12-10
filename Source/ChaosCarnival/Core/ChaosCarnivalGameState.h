#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "TurnSystem/TurnManager.h"
#include "ChaosCarnivalGameState.generated.h"

class UBoardMusicComponent;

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
 * the turn phase, the active player, the round and the round count here, and they replicate to all clients.
 *
 * Bind to OnTurnStateChanged (for example from a HUD panel) instead of polling.
 */
UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AChaosCarnivalGameState();

	/** @brief Gets the current turn phase. */
	UFUNCTION(BlueprintPure, Category="Turn")
	ETurnPhase GetTurnPhase() const { return TurnPhase; }

	/** @brief Gets the board index of the player whose turn it is, or INDEX_NONE while no turn is running. */
	UFUNCTION(BlueprintPure, Category="Turn")
	int32 GetActivePlayerIndex() const { return ActivePlayerIndex; }

	/** @brief Gets the current round, starting at 1. 0 means no TurnManager has reported yet. */
	UFUNCTION(BlueprintPure, Category="Turn")
	int32 GetRoundNumber() const { return RoundNumber; }

	/** @brief Gets how many rounds the match lasts. 0 means no TurnManager has reported yet. */
	UFUNCTION(BlueprintPure, Category="Turn")
	int32 GetMaxRounds() const { return MaxRounds; }

	/**
	 * @brief Server only: stores the turn state and sends it to every client.
	 * Does nothing if the values are unchanged. Called by the TurnManager.
	 * @param NewPhase The current turn phase.
	 * @param NewActivePlayerIndex Board index of the active player, or INDEX_NONE.
	 * @param NewRoundNumber The current round.
	 * @param NewMaxRounds How many rounds the match lasts.
	 */
	void SetTurnState(ETurnPhase NewPhase, int32 NewActivePlayerIndex, int32 NewRoundNumber, int32 NewMaxRounds);

	/** @brief Fired once per change of the turn state, on the server and on every client. */
	UPROPERTY(BlueprintAssignable, Category="Turn")
	FOnTurnStateChanged OnTurnStateChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** @brief Plays the board music on this machine, following TurnPhase. */
	UPROPERTY(VisibleAnywhere, Category="Audio")
	TObjectPtr<UBoardMusicComponent> BoardMusic;

	/** @brief The current turn phase. */
	UPROPERTY(ReplicatedUsing=OnRep_TurnState, BlueprintReadOnly, Category="Turn", meta=(AllowPrivateAccess="true"))
	ETurnPhase TurnPhase = ETurnPhase::NotStarted;

	/** @brief Board index of the player whose turn it is, or INDEX_NONE while no turn is running. */
	UPROPERTY(ReplicatedUsing=OnRep_TurnState, BlueprintReadOnly, Category="Turn", meta=(AllowPrivateAccess="true"))
	int32 ActivePlayerIndex = INDEX_NONE;

	/** @brief The current round, starting at 1. 0 means no TurnManager has reported yet. */
	UPROPERTY(ReplicatedUsing=OnRep_TurnState, BlueprintReadOnly, Category="Turn", meta=(AllowPrivateAccess="true"))
	int32 RoundNumber = 0;

	/**
	 * @brief How many rounds the match lasts, chosen by the host in the lobby. 0 means no TurnManager has reported yet.
	 * A change fires OnTurnStateChanged too, so a round counter showing "3/15" is redrawn.
	 */
	UPROPERTY(ReplicatedUsing=OnRep_TurnState, BlueprintReadOnly, Category="Turn", meta=(AllowPrivateAccess="true"))
	int32 MaxRounds = 0;

	/** @brief Shared by all four properties. */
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
	int32 BroadcastMaxRounds = 0;
};
