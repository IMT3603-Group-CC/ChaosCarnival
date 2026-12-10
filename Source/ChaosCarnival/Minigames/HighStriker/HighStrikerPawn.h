#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "HighStrikerPawn.generated.h"

class AController;
class AHighStrikerMinigame;
class APlayerController;
class APlayerState;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USceneComponent;
class USoundBase;
class UStaticMeshComponent;
class UTextRenderComponent;
struct FMinimalViewInfo;

/**
 * The tower a player mashes in High Striker.
 *
 * Every player gets one. It holds the tower, the ball that climbs it, the bell at the top and a name label
 * above the bell, and turns the player's Space or left mouse presses into presses for the minigame.
 * The ball follows the player's progress on every machine, so everyone sees how far everyone is.
 */
UCLASS()
class CHAOSCARNIVAL_API AHighStrikerPawn : public APawn
{
	GENERATED_BODY()

public:
	AHighStrikerPawn();

	/** Binds the press action. Called on the player's machine when they start controlling this pawn. */
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** Lists the properties sent from the server to every machine. */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * Server to this player's machine: starts the barker's countdown there, so its "GO!" comes when presses start
	 * to count. The minigame only runs on the server, so it tells each player through their pawn.
	 * @param GoServerTime When presses start to count, in server time.
	 */
	UFUNCTION(Client, Reliable)
	void ClientPlayCountdown(double GoServerTime);

	/**
	 * Called on the server when a player takes control of this tower. Asks the minigame to line up the towers
	 * straight away, so on the board the curtain opens on the final layout.
	 *
	 * @param NewController The controller that now controls this pawn
	 */
	virtual void PossessedBy(AController* NewController) override;

	/**
	 * Tells the player's camera where to look from: the shared camera while one is set, otherwise the tower's own camera.
	 *
	 * @param DeltaTime Seconds since the last frame
	 * @param OutResult The view to use: position, rotation, field of view and post process settings
	 */
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	/**
	 * Server only: connects the pawn to the minigame, so its presses count, and reads the player's name again for the label.
	 *
	 * @param InMinigame The minigame this pawn plays in
	 * @param InTargetPresses How many presses it takes to win
	 */
	void SetMinigame(AHighStrikerMinigame* InMinigame, int32 InTargetPresses);

	/**
	 * Server only: sets how many presses this player has made.
	 *
	 * @param NewPressCount The new number of presses
	 */
	void SetPressCount(int32 NewPressCount);
	
	/**
	 * Server only: sets the camera this player looks through, on every machine.
	 *
	 * @param InViewCamera The camera, or nothing to look through the pawn's own camera
	 */
	void SetViewCamera(AActor* InViewCamera);
	
   /**	
	* Server only: moves the tower to its spot in the row, on every machine.
	*
	* @param InTowerTransform Where the tower stands
	*/
	void SetTowerTransform(const FTransform& InTowerTransform);
	
	/** Server only: makes the bell wobble on every machine. Called for the player who reached the target. */
	void RingBell();

	/** Moves the ball toward the player's progress and wobbles the bell. Only ticks while one of them is moving. */
	virtual void Tick(float DeltaSeconds) override;

	/** Gets how many presses this player has made. */
	UFUNCTION(BlueprintPure, Category = "High Striker")
	int32 GetPressCount() const { return PressCount; }

	/** Gets how many presses it takes to win. */
	UFUNCTION(BlueprintPure, Category = "High Striker")
	int32 GetTargetPresses() const { return TargetPresses; }

	/** Gets how far the player is, from 0 (no presses) to 1 (reached the target). */
	UFUNCTION(BlueprintPure, Category = "High Striker")
	float GetProgress() const;

protected:
	/** Adds or removes the input mapping and updates the name label when control of this pawn changes. */
	virtual void NotifyControllerChanged() override;

	/**
	 * Updates the name label when the player's PlayerState arrives or changes.
	 *
	 * @param NewPlayerState The PlayerState now on this pawn, or nothing
	 * @param OldPlayerState The PlayerState that was on this pawn before, or nothing
	 */
	virtual void OnPlayerStateChanged(APlayerState* NewPlayerState, APlayerState* OldPlayerState) override;

	/** Remembers where the ball starts and how the bell rests, so Tick can move them from there. */
	virtual void BeginPlay() override;

	/** Removes the input mapping when the pawn is destroyed. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "High Striker")
	TObjectPtr<USceneComponent> Root;

	/** The pole the ball climbs. */
	UPROPERTY(VisibleAnywhere, Category = "High Striker")
	TObjectPtr<UStaticMeshComponent> TowerMesh;

	/** Climbs the tower. */
	UPROPERTY(VisibleAnywhere, Category = "High Striker")
	TObjectPtr<UStaticMeshComponent> BallMesh;

	/** Rings when the ball reaches the top. */
	UPROPERTY(VisibleAnywhere, Category = "High Striker")
	TObjectPtr<UStaticMeshComponent> BellMesh;

	/** Shows whose tower this is, above the bell: "YOU" on the player's own screen, their name for everyone else. */
	UPROPERTY(VisibleAnywhere, Category = "High Striker")
	TObjectPtr<UTextRenderComponent> NameLabel;

	/** The view used when the minigame has no shared camera for this many players. */
	UPROPERTY(VisibleAnywhere, Category = "High Striker")
	TObjectPtr<UCameraComponent> Camera;

	/** Maps Space and left mouse to PressAction. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> InputMapping;

	/** Fired once per press. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> PressAction;

	/** Higher than the board's mapping, so Space presses here don't also trigger board actions. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	int32 InputMappingPriority = 1;

	/** The most presses the server accepts from one player in one second. Stops macros and auto clickers. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker", meta = (ClampMin = "1"))
	int32 MaxPressesPerSecond = 20;
	
	/** How quickly the ball catches up with the player's progress. Higher is snappier, 0 makes it jump straight there. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker", meta = (ClampMin = "0"))
	float BallFollowSpeed = 8.f;

	/** Space left between the ball and the bell when the ball reaches the top. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker", meta = (Units = "cm"))
	float BellGap = 40.f;

	/** How long the bell wobbles after it rings. Keep it shorter than the minigame's Finish Delay. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker", meta = (ClampMin = "0.1", Units = "s"))
	float BellWobbleDuration = 0.8f;

	/** How far the bell tips to each side at the start of the wobble. The wobble gets smaller until it stops. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker", meta = (ClampMin = "0", Units = "deg"))
	float BellWobbleAngle = 15.f;

	/** The color of the player's own label, which says "YOU". */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker")
	FColor OwnLabelColor = FColor::Yellow;

	/** The color of the other players' labels, which show their names. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker")
	FColor OtherLabelColor = FColor::White;
	
	/** Played on the pressing player's own machine for every press. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker|Sound")
	TObjectPtr<USoundBase> HitSound;

	/** Played on every machine as the winner's ball shoots into the bell. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker|Sound")
	TObjectPtr<USoundBase> LaunchSound;

	/** Played on every machine when this tower's bell rings. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker|Sound")
	TObjectPtr<USoundBase> BellSound;

private:
	/** Called every time the player presses Space or left mouse. */
	void Press();

	/** Asks the server to count a press. */
	UFUNCTION(Server, Reliable)
	void ServerPress();

	/** Called on clients when a new press count arrives from the server. Starts moving the ball. */
	UFUNCTION()
	void OnRep_PressCount();

	/** Called on clients when the tower's spot arrives from the server. */
	UFUNCTION()
	void OnRep_TowerTransform();
	
	/** Called on clients when the time the bell rang arrives from the server. Starts the wobble. */
	UFUNCTION()
	void OnRep_BellRingTime();

	/**
	 * Moves the ball a step toward the height that matches the player's progress.
	 *
	 * @param DeltaSeconds Seconds since the last frame
	 * @return True while the ball is still moving
	 */
	bool MoveBall(float DeltaSeconds);

	/**
	 * Tips the bell to the angle for this moment of the wobble. Uses the server's clock, so every machine matches.
	 *
	 * @return True while the bell is still wobbling
	 */
	bool WobbleBell();

	/** Gets the server's clock, which is the same on every machine. */
	double GetServerTime() const;

	/** Finds the High Striker minigame in the level this pawn was spawned into, or nothing if there is none. */
	AHighStrikerMinigame* FindMinigameInLevel() const;

	/** Shows "YOU" above the tower on its own player's screen, and the player's name on everyone else's. */
	void UpdateNameLabel();
	
	/**
	 * Where the tower stands. Sent separately from normal movement, because a player's
	 * own pawn ignores movement updates from the server.
	 **/
	UPROPERTY(ReplicatedUsing = OnRep_TowerTransform)
	FTransform TowerTransform;
	
	/** When the bell rang, in server time. Negative until then. */
	UPROPERTY(ReplicatedUsing = OnRep_BellRingTime)
	double BellRingTime = -1.0;

	/** The ball's height on the tower with no presses. */
	float BallStartZ = 0.f;

	/** The bell's rotation when it is not wobbling. */
	FRotator BellRestRotation = FRotator::ZeroRotator;
	
	/**
	 * Server only: remembers the press unless the player has already pressed MaxPressesPerSecond times
	 * in the last second.
	 *
	 * @return True if the press is allowed
	 */
	bool RecordPressIfAllowed();

	/** Adds the input mapping if a local player controls this pawn. */
	void AddInputMapping();

	/** Removes the input mapping from the player it was added to. */
	void RemoveInputMapping();

	/** How many presses the server has counted for this player. */
	UPROPERTY(ReplicatedUsing = OnRep_PressCount)
	int32 PressCount = 0;

	/** How many presses it takes to win. Copied from the minigame, because the minigame isn't sent to clients. */
	UPROPERTY(Replicated)
	int32 TargetPresses = 0;
	
	/** The camera this player looks through. A camera placed in the minigame level. CalcCamera reads it every frame. */
	UPROPERTY(Replicated)
	TObjectPtr<AActor> ViewCamera;

	/** Server only: the minigame that counts this pawn's presses. */
	TWeakObjectPtr<AHighStrikerMinigame> Minigame;

	/** Server only: when the recent presses happened, for the spam guard. */
	TArray<double> RecentPressTimes;

	/** The player the input mapping was added to, so it gets removed from the same one. */
	TWeakObjectPtr<APlayerController> MappedController;
	
	/** Plays the launch and bell sounds at this tower's bell. */
	void PlayBellSounds();
};