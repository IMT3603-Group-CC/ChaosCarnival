#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "HighStrikerPawn.generated.h"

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

protected:
	/** Adds or removes the input mapping when control of this pawn changes. */
	virtual void NotifyControllerChanged() override;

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

private:
	/** Called every time the player presses Space or left mouse. */
	void Press();

	/** Adds the input mapping if a local player controls this pawn. */
	void AddInputMapping();

	/** Removes the input mapping from the player it was added to. */
	void RemoveInputMapping();

	/** The player the input mapping was added to, so it gets removed from the same one. */
	TWeakObjectPtr<APlayerController> MappedController;
};