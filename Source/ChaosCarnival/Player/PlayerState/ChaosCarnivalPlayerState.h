#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "ChaosCarnivalPlayerState.generated.h"

class UTicketComponent;
class UPlayerStatusComponent;
class UJokerCardComponent;
class UHealthComponent;

/**
 * @brief The player's state for the whole match.
 *
 * Owns one component per feature (Tickets, Joker Cards, Health).
 * Lives as long as the player is in the match, survives respawns,
 * and carries everything over between levels with seamless travel.
 */
UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AChaosCarnivalPlayerState();

	/** @brief Gets the player's Tickets. */
	UFUNCTION(BlueprintPure, Category="Components")
	UTicketComponent* GetTicketComponent() const { return TicketComponent; }

	/** @brief Gets the player's Joker Cards. */
	UFUNCTION(BlueprintPure, Category="Components")
	UJokerCardComponent* GetJokerCardComponent() const { return JokerCardComponent; }

	/** @brief Gets the player's health. */
	UFUNCTION(BlueprintPure, Category="Components")
	UHealthComponent* GetHealthComponent() const { return HealthComponent; }

	/** @brief Gets the player's turn status (turn number, active turn). */
	UFUNCTION(BlueprintPure, Category="Components")
	UPlayerStatusComponent* GetPlayerStatusComponent() const { return PlayerStatusComponent; }

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Board")
	TObjectPtr<AActor> CurrentTile = nullptr;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Board")
	int32 BoardPlayerIndex = INDEX_NONE;

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;


protected:
	/**
	 * @brief Copies all components to the new PlayerState during seamless travel.
	 * @param PlayerState The new PlayerState in the next level.
	 */
	virtual void CopyProperties(APlayerState* PlayerState) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UPlayerStatusComponent> PlayerStatusComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UTicketComponent> TicketComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UJokerCardComponent> JokerCardComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UHealthComponent> HealthComponent;
};