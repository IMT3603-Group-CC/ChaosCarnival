#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LobbySlab.generated.h"

class ALobbyPlayerState;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWidgetComponent;

/**
 * A round stage in the lobby that one player stands on. Place four in the lobby level, with Slab Index 0 to 3.
 *
 * When a player gets this slab, its spotlight and ring light up, their character stands on it, and their name shows
 * under it, with arrows to change character on their own machine. Not replicated: every machine reads the lobby's
 * players (ALobbyPlayerState) each frame and shows the slab to match.
 */
UCLASS()
class CHAOSCARNIVAL_API ALobbySlab : public AActor
{
	GENERATED_BODY()

public:
	ALobbySlab();

	virtual void Tick(float DeltaSeconds) override;

	/** Which player stands here. The lobby gives players slabs 0 to 3 in the order they join. */
	UPROPERTY(EditAnywhere, Category = "Lobby", meta = (ClampMin = "0", ClampMax = "3"))
	int32 SlabIndex = 0;

	/** The colour the ring glows and the spotlight is tinted while a player stands here. */
	UPROPERTY(EditAnywhere, Category = "Lobby")
	FLinearColor SlabColor = FLinearColor(0.42f, 0.012f, 0.035f);

	/**
	 * The podium the player stands on, like SM_CircusPodium, with its origin at the bottom centre. The character stands
	 * on top of it. Leave empty for a plain round stage.
	 */
	UPROPERTY(EditAnywhere, Category = "Lobby")
	TObjectPtr<UStaticMesh> StageMesh;

	/**
	 * Material for the glowing ring round the stage, with a "Color" vector and a "Glow" scalar parameter (M_LobbySlab).
	 * Also colours the plain round stage, when there is no Stage Mesh.
	 */
	UPROPERTY(EditAnywhere, Category = "Lobby")
	TObjectPtr<UMaterialInterface> SlabMaterial;

	/** Spotlight brightness while a player stands here. */
	UPROPERTY(EditAnywhere, Category = "Lobby", meta = (ClampMin = "0", Units = "cd"))
	float SpotlightIntensity = 150.0f;

	/** How brightly the ring glows while a player stands here. */
	UPROPERTY(EditAnywhere, Category = "Lobby", meta = (ClampMin = "0"))
	float RingGlow = 20.0f;

	/** Seconds the slab takes to light up or go dark. */
	UPROPERTY(EditAnywhere, Category = "Lobby", meta = (ClampMin = "0.01", Units = "s"))
	float FadeTime = 0.4f;

	/** Puts the Stage Mesh in place of the plain stage, and the character on top of it. */
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;

private:
	/** The lobby player standing on this slab, or null. */
	const ALobbyPlayerState* FindPlayer() const;

	/** Puts the character on the slab, or takes it off for INDEX_NONE. */
	void ShowCharacter(int32 CharacterIndex);

	/** Shows the player's name and character under the slab. */
	void UpdateLabel(const ALobbyPlayerState* Player);

	UPROPERTY(VisibleAnywhere, Category = "Lobby")
	TObjectPtr<UStaticMeshComponent> Platform;

	UPROPERTY(VisibleAnywhere, Category = "Lobby")
	TObjectPtr<UStaticMeshComponent> Ring;

	UPROPERTY(VisibleAnywhere, Category = "Lobby")
	TObjectPtr<USpotLightComponent> Spotlight;

	UPROPERTY(VisibleAnywhere, Category = "Lobby")
	TObjectPtr<USkeletalMeshComponent> Character;

	UPROPERTY(VisibleAnywhere, Category = "Lobby")
	TObjectPtr<UWidgetComponent> Label;

	/** The engine cylinder, for the plain round stage. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> PlainStageMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMaterial;

	/** How lit the slab is: 0 dark, 1 lit. */
	float Lit = 0.0f;

	/** The character on the slab now, or INDEX_NONE. */
	int32 ShownCharacter = INDEX_NONE;

	/** The player on the slab last frame, to hear them join. */
	TWeakObjectPtr<const ALobbyPlayerState> ShownPlayer;

	/** Plays the join sound for a player who just got this slab, and the swap sound when they change character. */
	void PlaySounds(const ALobbyPlayerState* Player);
};
