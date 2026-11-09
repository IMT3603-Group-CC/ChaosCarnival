#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerStatusComponent.generated.h"

/**
 * @brief The player's place in the turn system, visible to every client.
 *
 * The TurnManager only runs on the server, so it writes the player's turn number
 * and whether it is their turn here. This component replicates, so the HUD on
 * every machine can read it.
 */
UCLASS(ClassGroup=(ChaosCarnival), meta=(BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UPlayerStatusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerStatusComponent();

	/** @brief True while it is this player's turn. */
	UFUNCTION(BlueprintPure, Category="Status")
	bool IsActiveTurn() const { return bIsActiveTurn; }

	/** @brief The player's position in the turn order (0 = first), or -1 if not registered yet. */
	UFUNCTION(BlueprintPure, Category="Status")
	int32 GetTurnIndex() const { return TurnIndex; }

	/** @brief Sets whether it is this player's turn (server only). */
	void SetActiveTurn(bool bActive);

	/** @brief Sets the player's position in the turn order (server only). */
	void SetTurnIndex(int32 NewTurnIndex);

	/** @brief Copies the turn index from another component. Used during seamless travel. */
	void CopyFrom(const UPlayerStatusComponent& Other);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	/** @brief Whether it is this player's turn (replicated). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Status")
	bool bIsActiveTurn = false;

	/** @brief Position in the turn order (replicated). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Status")
	int32 TurnIndex = INDEX_NONE;

private:
	/** @brief True if this runs on the server. */
	bool IsServer() const;
};