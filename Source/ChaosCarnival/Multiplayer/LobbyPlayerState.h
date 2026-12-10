#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "LobbyPlayerState.generated.h"

/**
 * A player in the lobby. Knows whether they are the host, which slab they stand on and which character they picked.
 * Their name and character are carried over to the board when the game starts.
 */
UCLASS()
class CHAOSCARNIVAL_API ALobbyPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	/** True for the player hosting the game. */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	bool IsHost() const { return bIsHost; }

	/** Server only. */
	void SetIsHost(bool bNewIsHost);

	/** The slab in the lobby the player stands on (0 to 3), or INDEX_NONE before they have one. */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	int32 GetSlabIndex() const { return SlabIndex; }

	/** Server only. */
	void SetSlabIndex(int32 NewSlabIndex);

	/**
	 * The character the player picked: an index into Project Settings > Chaos Carnival > Player Characters,
	 * or INDEX_NONE before they have one.
	 */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	int32 GetCharacterIndex() const { return CharacterIndex; }

	/** Server only. */
	void SetCharacterIndex(int32 NewCharacterIndex);

	/** True once the player has typed the secret code, so they can pick the secret characters. Server only. */
	bool HasSecretCharacters() const { return bHasSecretCharacters; }

	/** Lets the player pick the secret characters from now on. Server only. */
	void UnlockSecretCharacters() { bHasSecretCharacters = true; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	/** Gives the player's character to their board PlayerState when everyone travels to the board. */
	virtual void CopyProperties(APlayerState* PlayerState) override;

private:
	UPROPERTY(Replicated)
	bool bIsHost = false;

	UPROPERTY(Replicated)
	int32 SlabIndex = INDEX_NONE;

	UPROPERTY(Replicated)
	int32 CharacterIndex = INDEX_NONE;

	bool bHasSecretCharacters = false;
};
