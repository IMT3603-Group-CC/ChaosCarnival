#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerCharacterAnimComponent.generated.h"

class UAnimSequence;

/**
 * Plays a player character's idle while the pawn stands still, its walk while it moves and its run while it moves fast.
 * The walk and run are sped up to the pawn's speed, so the feet keep up with the ground.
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
	 * Sets the animations to play and starts the right one now. All must use the skeleton of the pawn's mesh.
	 * @param Idle Played while the pawn stands still.
	 * @param Moving Played while the pawn moves.
	 * @param Run Played while the pawn moves faster than RunSpeed. Without it, the pawn walks at any speed.
	 * @param Push Played once by PlayPush.
	 */
	void SetAnimations(UAnimSequence* Idle, UAnimSequence* Moving, UAnimSequence* Run = nullptr, UAnimSequence* Push = nullptr);

	/**
	 * Plays the push once, like when the player shoves, then goes back to idle, walk or run.
	 * It moves the whole body, so the legs stand still during it. Does nothing without a push.
	 */
	void PlayPush();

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

	/** Above this speed the pawn runs instead of walking, if its character has a run. */
	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "0", Units = "cm/s"))
	float RunSpeed = 200.0f;

	/** Speed the run animation's steps are made for: the carnival characters' run matches about 283 cm/s. */
	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "1", Units = "cm/s"))
	float RunAnimationSpeed = 283.33f;

	/** Fastest the run is played, for when a pawn flies across the ground, like after a shove. */
	UPROPERTY(EditAnywhere, Category = "Animation", meta = (ClampMin = "1"))
	float MaxRunPlayRate = 2.0f;

private:
	/** Plays idle, walk or run to match how fast the pawn moves now. */
	void UpdateAnimation();

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> MovingAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> RunAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> PushAnimation;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> PlayingAnimation;

	/** Seconds left of the push. While above 0, idle, walk and run wait. */
	float PushTimeLeft = 0.0f;
};
