#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckTarget.generated.h"

class UBoxComponent;
class USceneComponent;
class USoundBase;
class UStaticMeshComponent;

/**
 * A clown rubber duck in the Duck Shooting booth that moves back and forth. Players score points by shooting it.
 *
 * The duck's look is a mesh: SM_DuckPurpleHat by default. Give a duck worth more points SM_DuckGoldHat instead,
 * on its Model component, so players can spot it. It faces the players, who stand on the actor's -X side.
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
	/** Shows the duck as down if it already is when a player's machine starts it. */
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

	/** Stays still and marks the middle of the duck's path. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TObjectPtr<USceneComponent> Root;

	/** The duck itself, which moves. The model and the hit box are attached to it, at the middle of the duck's body. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TObjectPtr<USceneComponent> Duck;

	/** What the duck looks like. Pick another mesh here, for example the gold-hat duck. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TObjectPtr<UStaticMeshComponent> Model;

	/** What shots hit: a box around the whole duck, hat included. */
	UPROPERTY(VisibleAnywhere, Category = "Duck")
	TObjectPtr<UBoxComponent> HitBox;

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

	/** Played at the duck on every player's machine when it is shot. */
	UPROPERTY(EditAnywhere, Category = "Duck|Sounds")
	TSoftObjectPtr<USoundBase> HitSound;

	/** True while the duck is down after being shot. */
	UPROPERTY(ReplicatedUsing = OnRep_KnockedDown)
	bool bKnockedDown = false;

	FTimerHandle StandUpTimer;
};
