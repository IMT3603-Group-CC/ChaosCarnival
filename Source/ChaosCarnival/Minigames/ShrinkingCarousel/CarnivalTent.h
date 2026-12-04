#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CarnivalTent.generated.h"

class UInstancedStaticMeshComponent;
class USpotLightComponent;

/**
 * A circus big top seen from the inside, the backdrop of the Shrinking Carousel.
 *
 * BP_CarnivalTent holds the tent itself: a striped wall and roof with bunting flags and strings of glowing bulbs,
 * balloons along the wall, a ring light shining down on the carousel, and coloured spotlights. This class only moves
 * it: the spotlights tagged SweepLight sweep across the carousel while they change colour, and the balloon sets
 * tagged Balloon bob up and down. It is only for looks, so it is not sent over the network.
 *
 * The tent closes the arena in, so it looks the same whether the level is played on its own or loaded far away
 * from the board by the Minigame Manager.
 */
UCLASS()
class CHAOSCARNIVAL_API ACarnivalTent : public AActor
{
	GENERATED_BODY()

public:
	ACarnivalTent();

	/** Sweeps the spotlights and bobs the balloons. */
	virtual void Tick(float DeltaSeconds) override;

protected:
	/** Finds the spotlights and balloons to move. */
	virtual void BeginPlay() override;

	/** How fast the spotlights sweep around, in degrees per second. */
	UPROPERTY(EditAnywhere, Category = "Tent")
	float SweepSpeed = 40.f;

	/** How many times per second the spotlights go through all the colours. */
	UPROPERTY(EditAnywhere, Category = "Tent", meta = (ClampMin = "0"))
	float ColorCycleSpeed = 0.15f;

	/** How far the balloons bob up and down. */
	UPROPERTY(EditAnywhere, Category = "Tent", meta = (ClampMin = "0", Units = "cm"))
	float BalloonBobHeight = 40.f;

	/** How fast the balloons bob. */
	UPROPERTY(EditAnywhere, Category = "Tent", meta = (ClampMin = "0"))
	float BalloonBobSpeed = 1.3f;

private:
	/** The spotlights tagged SweepLight, in name order. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USpotLightComponent>> SweepLights;

	/** The balloon sets tagged Balloon, in name order. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BalloonSets;

	/** Where each balloon floats when it is in the middle of its bob, per balloon set. */
	TArray<TArray<FTransform>> BalloonRestTransforms;
};
