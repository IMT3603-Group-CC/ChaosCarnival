#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerCharacterAnimComponent.generated.h"

class UAnimSequence;

/**
 * Plays a player character's idle while the pawn stands still and its walk while it moves, sped up to the pawn's speed.
 * For pawns that move with CharacterMovement and have no Anim Blueprint, like the minigame pawns.
 * AChaosCarnivalPlayerState adds it on every machine when it shows the player's character on such a pawn.
 */
UCLASS(ClassGroup = (Animation))
class CHAOSCARNIVAL_API UPlayerCharacterAnimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerCharacterAnimComponent();

	/**
	 * Sets the animations to play and starts the right one now. Both must use the skeleton of the pawn's mesh.
	 * @param Idle Played while the pawn stands still.
	 * @param Moving Played while the pawn moves.
	 */
	void SetAnimations(UAnimSequence* Idle, UAnimSequence* Moving);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Speed the walk animation's steps are made for. Measured on the carnival characters' walk: about 75 cm/s. */
	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "1", Units = "cm/s"))
	float WalkAnimationSpeed = 75.0f;

	/** Fastest the walk is played, so fast pawns scurry instead of flailing. */
	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "1"))
	float MaxWalkPlayRate = 2.5f;

	/** Below this speed the pawn counts as standing still. */
	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "0", Units = "cm/s"))
	float MovingSpeed = 10.0f;

private:
	/** Plays idle or walk to match how fast the pawn moves now. */
	void UpdateAnimation();

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> MovingAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> PlayingAnimation;
};
