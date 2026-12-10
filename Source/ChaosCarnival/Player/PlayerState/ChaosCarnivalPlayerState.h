#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Settings/ChaosCarnivalSettings.h"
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

	/**
	 * @brief Server only: the tile the player last stepped off, so the board knows which way they walked into
	 * CurrentTile. After a push back, a tile that leads to the new tile. Null before the player's first step. Not replicated.
	 */
	UPROPERTY(Transient)
	TObjectPtr<AActor> PreviousTile = nullptr;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Board")
	int32 BoardPlayerIndex = INDEX_NONE;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Board")
	int32 SuspendedRound = INDEX_NONE;

	/**
	 * @brief Gets which character the player is shown as.
	 * @return Index into Project Settings > Chaos Carnival > Player Characters, or INDEX_NONE before one is given.
	 */
	UFUNCTION(BlueprintPure, Category = "Character")
	int32 GetCharacterIndex() const { return CharacterIndex; }

	/** @brief Gets the name of the player's character, e.g. "Jinx". Empty before a character is given. */
	UFUNCTION(BlueprintPure, Category = "Character")
	FText GetCharacterName() const;

	/**
	 * @brief Gets the player's character: its name, model, animations and portrait, for example to show it
	 * somewhere other than on the player's pawn. All empty before a character is given.
	 */
	UFUNCTION(BlueprintPure, Category = "Character")
	FPlayerCharacterOption GetCharacter() const;

	/**
	 * @brief Server: shows the player as this character, on every machine and on every pawn they control.
	 * @param NewCharacterIndex Index into Project Settings > Chaos Carnival > Player Characters.
	 */
	void SetCharacterIndex(int32 NewCharacterIndex);

	/**
	 * @brief Gives a pawn the player's character model and animations. Pawns that use an Anim Blueprint are left alone.
	 * Called whenever the player gets a pawn; the board movement component also calls it when it starts.
	 * @param Pawn The pawn to change. Does nothing unless it is a Character.
	 */
	void ApplyCharacterToPawn(APawn* Pawn) const;

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;

	virtual void PostInitializeComponents() override;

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

private:
	UFUNCTION()
	void OnRep_CharacterIndex();

	/** @brief Shows the character on each new pawn, e.g. the minigame pawn and the board pawn again afterwards. */
	UFUNCTION()
	void HandlePawnSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn);

	/** @brief The player's hurt voice when they lose health, on every machine. Losing the last of it is HandleDied. */
	UFUNCTION()
	void HandleHealthChanged(int32 NewHealth, int32 MaxHealth, int32 Delta);

	/** @brief The player's voice when they lose their last health, on every machine. */
	UFUNCTION()
	void HandleDied(AActor* DeadActor);

	/** @brief See GetCharacterIndex. */
	UPROPERTY(ReplicatedUsing = OnRep_CharacterIndex)
	int32 CharacterIndex = INDEX_NONE;
};
