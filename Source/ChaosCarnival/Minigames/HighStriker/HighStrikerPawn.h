#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "HighStrikerPawn.generated.h"

class UHighStrikerHudWidget;
class AHighStrikerMinigame;
class APlayerController;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USceneComponent;
class UStaticMeshComponent;

/**
 * The tower a player mashes in High Striker.
 *
 * Every player gets one. It holds the tower, the ball that climbs it and the bell at the top,
 * and turns the player's Space or left mouse presses into presses for the minigame.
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
	 * Server only: connects the pawn to the minigame, so its presses count.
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
	 * Server only: sets the camera this player looks through.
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
	
	/** Server only: launches the ball up the tower, as high as the player's progress, on every machine. */
	void Launch();

	/** Moves the ball during the launch. Only ticks while the ball is flying. */
	virtual void Tick(float DeltaSeconds) override;

	/** Points the player's view at the shared camera again, because starting to control a pawn resets the view. */
	virtual void PawnClientRestart() override;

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
	/** Adds or removes the input mapping when control of this pawn changes. */
	virtual void NotifyControllerChanged() override;
	
	/** Remembers where the ball starts, so the launch can move it from there. */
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

	/** Temporary view for testing. Replaced by the shared camera in milestone 4. */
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
	
	/** The HUD shown to the player controlling this pawn. Set it to WBP_HighStrikerHud. */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UHighStrikerHudWidget> HudClass;
	
	/** How long the ball takes to fly up. Keep it shorter than the minigame's Finish Delay. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker", meta = (ClampMin = "0.1", Units = "s"))
	float LaunchDuration = 1.5f;

	/** Space left between the ball and the bell when the ball reaches the top. */
	UPROPERTY(EditDefaultsOnly, Category = "High Striker", meta = (Units = "cm"))
	float BellGap = 40.f;

private:
	/** Called every time the player presses Space or left mouse. */
	void Press();

	/** Asks the server to count a press. */
	UFUNCTION(Server, Reliable)
	void ServerPress();

	/** Called on clients when a new press count arrives from the server. */
	UFUNCTION()
	void OnRep_PressCount();

	/** Called on clients when the camera to look through arrives from the server. */
	UFUNCTION()
	void OnRep_ViewCamera();
	
	/** Called on clients when the tower's spot arrives from the server. */
	UFUNCTION()
	void OnRep_TowerTransform();
	
	/** Called on clients when the launch time arrives from the server. */
	UFUNCTION()
	void OnRep_LaunchStartTime();

	/** Starts moving the ball on this machine. */
	void StartLaunchAnimation();

	/** Gets the server's clock, which is the same on every machine. */
	double GetServerTime() const;

	/** Makes the local player look through ViewCamera, if this is their pawn. */
	void ApplyViewCamera();
	
	/**
	 * Where the tower stands. Sent separately from normal movement, because a player's
	 * own pawn ignores movement updates from the server.
	 **/
	UPROPERTY(ReplicatedUsing = OnRep_TowerTransform)
	FTransform TowerTransform;
	
	/** When the ball was launched, in server time. Negative until then. */
	UPROPERTY(ReplicatedUsing = OnRep_LaunchStartTime)
	double LaunchStartTime = -1.0;

	/** The ball's height on the tower before the launch. */
	float BallStartZ = 0.f;
	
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
	
	/** Shows the HUD if a local player controls this pawn. */
	void ShowHud();

	/** Removes the HUD from the screen. */
	void HideHud();

	/** How many presses the server has counted for this player. */
	UPROPERTY(ReplicatedUsing = OnRep_PressCount)
	int32 PressCount = 0;

	/** How many presses it takes to win. Copied from the minigame, because the minigame isn't sent to clients. */
	UPROPERTY(Replicated)
	int32 TargetPresses = 0;
	
	/** The camera this player looks through. A camera placed in the minigame level. */
	UPROPERTY(ReplicatedUsing = OnRep_ViewCamera)
	TObjectPtr<AActor> ViewCamera;

	/** Server only: the minigame that counts this pawn's presses. */
	TWeakObjectPtr<AHighStrikerMinigame> Minigame;

	/** Server only: when the recent presses happened, for the spam guard. */
	TArray<double> RecentPressTimes;

	/** The player the input mapping was added to, so it gets removed from the same one. */
	TWeakObjectPtr<APlayerController> MappedController;
	
	/** The HUD on screen. Only exists on the machine of the player controlling this pawn. */
	UPROPERTY(Transient)
	TObjectPtr<UHighStrikerHudWidget> Hud;
};