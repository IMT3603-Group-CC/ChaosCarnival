#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckTarget.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USceneComponent;
class USoundBase;

/** The duck's groups of shapes. Defined in DuckTarget.cpp. */
enum class EDuckPart : uint8;

/**
 * A clown rubber duck in the Duck Shooting booth that moves back and forth. Players score points by shooting it.
 *
 * The duck is built from simple shapes: a yellow rubber duck with a clown's red nose, red hair, white eye makeup,
 * a ruff around its neck and a pointed hat. It faces the players, who stand on the actor's -X side.
 * Ducks worth more than 1 point wear a hat in another color, so players can spot them.
 *
 * Place it where the middle of its path should be. The duck slides sideways (along the actor's Y axis)
 * TravelDistance from end to end. Every machine works out where the duck is from the server's clock,
 * so all players see it in the same place without sending its movement.
 * A shot duck disappears and comes back after RespawnDelay.
 */
UCLASS()
class CHAOSCARNIVAL_API ADuckTarget : public AActor
{
	GENERATED_BODY()

public:
	ADuckTarget();

	virtual void Tick(float DeltaSeconds) override;

	/** Builds the duck in the editor, so it can be seen while placing it. */
	virtual void OnConstruction(const FTransform& Transform) override;

	/**
	 * Server only: knocks the duck down, if it is standing.
	 *
	 * @return true if the duck was knocked down; false if it was already down
	 */
	bool TryKnockDown();

	/** Gets the points for shooting this duck. */
	UFUNCTION(BlueprintPure, Category = "Duck")
	int32 GetPoints() const { return Points; }

	/** True while the duck is down after being shot. */
	UFUNCTION(BlueprintPure, Category = "Duck")
	bool IsKnockedDown() const { return bKnockedDown; }

protected:
	/** Builds the duck again in the game. */
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** Stands the duck back up after it was shot. */
	void StandUp();

	/** Shows that the duck went down or stood up, and plays the hit sound when it goes down. */
	UFUNCTION()
	void OnRep_KnockedDown();

	/** Hides the duck while it is down, so it can't be seen or shot. */
	void UpdateKnockedDownLook();

	/** Gets the server's game time, which every machine knows. */
	double GetServerTime() const;

	/** Places every shape of the duck and sets the colors. */
	void BuildDuck();

	/**
	 * Adds one shape to a group. Shapes are placed from the middle of the duck's body.
	 *
	 * @param Part The group, which decides the shape's mesh and color
	 * @param Center Where the middle of the shape is
	 * @param Size How big the shape is along its own X, Y and Z
	 * @param Rotation How the shape is turned
	 */
	void Add(EDuckPart Part, const FVector& Center, const FVector& Size, const FQuat& Rotation = FQuat::Identity);

	/** Stays still and marks the middle of the duck's path. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TObjectPtr<USceneComponent> Root;

	/** The duck itself, which moves. Every part of the duck is attached to it, at the middle of the duck's body. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TObjectPtr<USceneComponent> Duck;

	/** What shots hit: a box around the whole duck, hat included. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TObjectPtr<UBoxComponent> HitBox;

	/** The duck's shapes, one group for each EDuckPart. Every shape in a group has the same mesh and color. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Shapes;

	/** The engine's basic shape material, which has a Color setting. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	/** Points for shooting this duck. Give a golden duck more. */
	UPROPERTY(EditAnywhere, Category = "Duck", meta = (ClampMin = "1"))
	int32 Points = 1;

	/** How far the duck moves from one end of its path to the other. */
	UPROPERTY(EditAnywhere, Category = "Duck", meta = (ClampMin = "0", Units = "cm"))
	float TravelDistance = 800.f;

	/** How fast the duck moves. */
	UPROPERTY(EditAnywhere, Category = "Duck", meta = (ClampMin = "0", Units = "cm/s"))
	float Speed = 300.f;

	/** Where along its path the duck starts, from 0 to 1. Give ducks in a row different values; 0.5 makes a duck go the opposite way. */
	UPROPERTY(EditAnywhere, Category = "Duck", meta = (ClampMin = "0", ClampMax = "1"))
	float StartOffset = 0.f;

	/** How long a shot duck stays down. */
	UPROPERTY(EditAnywhere, Category = "Duck", meta = (ClampMin = "0", Units = "s"))
	float RespawnDelay = 1.5f;

	/** The color of the duck's body, head and wings. */
	UPROPERTY(EditAnywhere, Category = "Duck|Look")
	FLinearColor BodyColor = FLinearColor(1.f, 0.8f, 0.05f);

	/** The color of the hat on ducks worth 1 point. */
	UPROPERTY(EditAnywhere, Category = "Duck|Look")
	FLinearColor HatColor = FLinearColor(0.45f, 0.08f, 0.75f);

	/** The color of the hat on ducks worth more than 1 point, so players can spot them. */
	UPROPERTY(EditAnywhere, Category = "Duck|Look")
	FLinearColor BonusHatColor = FLinearColor(1.f, 0.6f, 0.05f);

	/** Played at the duck on every player's machine when it is shot. */
	UPROPERTY(EditAnywhere, Category = "Duck|Sounds")
	TSoftObjectPtr<USoundBase> HitSound;

	/** True while the duck is down after being shot. */
	UPROPERTY(ReplicatedUsing = OnRep_KnockedDown)
	bool bKnockedDown = false;

	FTimerHandle StandUpTimer;
};
