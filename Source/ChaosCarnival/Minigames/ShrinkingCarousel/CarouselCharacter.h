#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "CarouselCharacter.generated.h"

class ACarouselCharacter;
class ACarouselPlatform;
class AShrinkingCarouselMinigame;
class UCameraComponent;
class UCarouselHudWidget;
class UInputAction;
class UInputMappingContext;
class ULocalPlayer;
class USoundBase;
struct FInputActionValue;

/**
 * Fired on the server and on every player's machine when a player falls off the carousel.
 *
 * @param FallenCharacter The player who fell off
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FCarouselPlayerFellOff,
	ACarouselCharacter*,
	FallenCharacter
);

/**
 * The character players control in the Shrinking Carousel minigame.
 *
 * Runs with WASD, the arrow keys or the left stick, and shoves nearby players away with Space, the left mouse button
 * or the bottom face button. The camera hangs above the carousel at a fixed angle and does not turn with the spin,
 * so up is always up on the screen.
 *
 * The server decides every shove. The player's machine only asks for one, and both check the cooldown.
 * A player who falls off is frozen and hidden below the carousel, so their camera keeps showing the arena.
 * While a player is in the tent, their machine turns off the board's sun and sky, so the tent looks the same
 * on the board as when its level is played on its own, and shows the minigame HUD on their screen.
 * Nobody can move or shove during the minigame's countdown, or once the round is decided.
 * Every machine plays a sound when a player shoves, and a scream when a player goes over the edge.
 * Make a Blueprint child (BP_CarouselPlayer) to set the mesh, the input assets and the HUD.
 */
UCLASS()
class CHAOSCARNIVAL_API ACarouselCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ACarouselCharacter();

	/** Shoves nearby players away, if the cooldown has run out. Call it on the player's own machine. */
	UFUNCTION(BlueprintCallable, Category = "Shove")
	void Shove();

	/** Gets the seconds until this player can shove again, 0 when ready. Correct on the player's own machine. */
	UFUNCTION(BlueprintPure, Category = "Shove")
	float GetShoveCooldownRemaining() const;

	/** Gets how long a player has to wait between shoves. */
	UFUNCTION(BlueprintPure, Category = "Shove")
	float GetShoveCooldown() const { return ShoveCooldown; }

	/** True once this player has fallen off the carousel. */
	UFUNCTION(BlueprintPure, Category = "Carousel")
	bool HasFallenOff() const { return bFellOff; }

	/** True while this player can move and shove: while the minigame is being played, and before falling off. */
	UFUNCTION(BlueprintPure, Category = "Carousel")
	bool CanPlay() const;

	/** Fired on the server and on every player's machine when this player falls off. The minigame uses it for the placements. */
	UPROPERTY(BlueprintAssignable, Category = "Carousel")
	FCarouselPlayerFellOff OnFellOff;

	/** Finds the carousel once its level has loaded, and checks on the server whether this player has fallen off. */
	virtual void Tick(float DeltaSeconds) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Connects the move and shove input. */
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** Adds the carousel controls when a player takes control of this character, and removes them when they leave. */
	virtual void NotifyControllerChanged() override;

protected:
	/** Puts the camera above the carousel, if its level has loaded on this machine. */
	virtual void BeginPlay() override;

	/** Removes the carousel controls and turns the board's sky back on. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Called on every machine when this player shoves. Add effects and sounds here. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Shove")
	void OnShove();

	/** Called on every machine when this player is hit by a shove. Add effects and sounds here. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Shove")
	void OnShoved();

	// Input

	/** The carousel controls. Added while a player controls this character. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> InputMapping;

	/** A 2D value: X is right, Y is away from the camera. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ShoveAction;

	// HUD

	/** The minigame HUD shown on the player's own screen: a Widget Blueprint with CarouselHudWidget as its parent. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCarouselHudWidget> HudClass;

	// Camera

	/** How far the camera is from the middle of the carousel, along the ground. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (Units = "cm"))
	float CameraDistance = 1500.f;

	/** How high the camera is above the carousel. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (Units = "cm"))
	float CameraHeight = 1700.f;

	/** Which side the camera looks from, in degrees around the carousel. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float CameraYaw = 0.f;

	// Shove

	/** How close other players have to be to get shoved, measured between their middles. */
	UPROPERTY(EditDefaultsOnly, Category = "Shove", meta = (ClampMin = "0", Units = "cm"))
	float ShoveRadius = 220.f;

	/** How fast a shoved player flies away, sideways. */
	UPROPERTY(EditDefaultsOnly, Category = "Shove", meta = (ClampMin = "0", Units = "cm/s"))
	float ShoveStrength = 900.f;

	/** How fast a shoved player is thrown upwards. Without it, the floor stops them almost at once. */
	UPROPERTY(EditDefaultsOnly, Category = "Shove", meta = (ClampMin = "0", Units = "cm/s"))
	float ShoveLift = 300.f;

	/** How long a player has to wait between shoves. */
	UPROPERTY(EditDefaultsOnly, Category = "Shove", meta = (ClampMin = "0", Units = "s"))
	float ShoveCooldown = 1.5f;

	// Falling off

	/** How far below the carousel a falling player counts as fallen off. Deep enough that they have dropped out of sight. */
	UPROPERTY(EditDefaultsOnly, Category = "Carousel", meta = (ClampMin = "0", Units = "cm"))
	float FallOffDepth = 600.f;

	// Sound

	/** Played on every machine when this player shoves. */
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TSoftObjectPtr<USoundBase> ShoveSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0", ClampMax = "4"))
	float ShoveVolume = 1.f;

	/**
	 * Played on every machine as soon as this player drops below the carousel, going over the edge or falling with a ring,
	 * instead of when they count as fallen off. It follows them down.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TSoftObjectPtr<USoundBase> FallSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0", ClampMax = "4"))
	float FallVolume = 1.f;

	/** How far below the carousel a player has to drop before the fall sound plays. A shove's hop never goes this low. */
	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0", Units = "cm"))
	float FallSoundDepth = 50.f;

private:
	/** Freezes and hides the character where it is, instead of letting it fall forever. */
	void ApplyFellOff();

	UFUNCTION()
	void OnRep_FellOff();

	/** Set by the server when this player falls off. */
	UPROPERTY(ReplicatedUsing = OnRep_FellOff)
	bool bFellOff = false;

	/** The height of the carousel, found when the character starts. */
	float CarouselHeight = 0.f;

	void Move(const FInputActionValue& Value);

	UFUNCTION(Server, Reliable)
	void ServerShove();

	/** Pushes every other carousel player in range away. Server only. */
	void PerformShove();

	/** Shows the shove and the hit on every machine. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShove(const TArray<ACarouselCharacter*>& HitCharacters);

	/** Launches this character on its own player's machine too, so the push shows at once instead of after a correction. */
	UFUNCTION(Client, Reliable)
	void ClientLaunch(FVector_NetQuantize10 ShoveVelocity);

	/** Plays the character's push animation and the shove sound on this machine. */
	void PlayShoveEffects();

	/** Plays the fall sound on this machine, following the player down. */
	void PlayFallSound();

	/** Set once the fall sound has played on this machine, so it plays only once. */
	bool bFallSoundPlayed = false;

	void AddInputMapping();
	void RemoveInputMapping();

	/**
	 * Looks for the carousel. Once found, puts the camera above it and remembers its height.
	 * Tried every frame until found, because the carousel's level can load on a player's machine after their character.
	 *
	 * @return true if the carousel was found
	 */
	bool FindCarousel();

	/** Turns off the board's sun, sky light, sky, fog and clouds on this machine. They light up the inside of the tent. */
	void HideBoardSky();

	/** Turns the board's sky back on. */
	void RestoreBoardSky();

	/** Shows the minigame HUD on this player's screen. */
	void ShowHud();

	/** Removes the minigame HUD again. */
	void HideHud();

	/** The carousel this character plays on, once its level has loaded on this machine. */
	TWeakObjectPtr<ACarouselPlatform> Carousel;

	/** The minigame in the carousel's level, for its countdown. */
	TWeakObjectPtr<AShrinkingCarouselMinigame> Minigame;

	/** The minigame HUD on this player's screen, while they control this character. */
	UPROPERTY(Transient)
	TObjectPtr<UCarouselHudWidget> Hud;

	/** The board's sky parts turned off by HideBoardSky, to turn back on. */
	TArray<TWeakObjectPtr<USceneComponent>> HiddenBoardSky;

	bool bBoardSkyHidden = false;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** When this player last shoved, in this machine's game time. */
	double LastShoveTime = -1000.0;

	/** The local player the carousel controls were added for, so they can be removed again. */
	TWeakObjectPtr<ULocalPlayer> InputMappingPlayer;
};
