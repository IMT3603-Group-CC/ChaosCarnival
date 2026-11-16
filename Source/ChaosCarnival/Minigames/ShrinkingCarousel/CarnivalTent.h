#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CarnivalTent.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USpotLightComponent;

/**
 * A circus big top seen from the inside, the backdrop of the Shrinking Carousel.
 *
 * A striped wall and roof with bunting flags and strings of glowing bulbs, balloons bobbing along the wall,
 * a ring light shining down on the carousel, and coloured spotlights sweeping across it.
 * Everything is built in code and is only for looks: it has no collision and is not sent over the network.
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

	/** Builds the tent, so it shows in the editor and updates when the settings change. */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Sweeps the spotlights and bobs the balloons. */
	virtual void Tick(float DeltaSeconds) override;

	/** How many party colours the flags, bulbs, balloons and spotlights use. */
	static constexpr int32 PartyColorCount = 4;

	/** The most sweeping spotlights. */
	static constexpr int32 MaxSweepLights = 8;

protected:
	/** Builds the tent again, in case the level was loaded without building it. */
	virtual void BeginPlay() override;

	// Shape

	/** How far the wall is from the middle. */
	UPROPERTY(EditAnywhere, Category = "Tent|Shape", meta = (ClampMin = "500", Units = "cm"))
	float Radius = 2400.f;

	/** The height of the top of the wall, where the roof starts. */
	UPROPERTY(EditAnywhere, Category = "Tent|Shape", meta = (Units = "cm"))
	float WallTop = 2200.f;

	/** How far down the wall goes. Below the carousel, so players fall into a deep pit. */
	UPROPERTY(EditAnywhere, Category = "Tent|Shape", meta = (Units = "cm"))
	float WallBottom = -2600.f;

	/** The height of the top of the roof. */
	UPROPERTY(EditAnywhere, Category = "Tent|Shape", meta = (Units = "cm"))
	float RoofTop = 3600.f;

	/** How many stripes go around the tent. */
	UPROPERTY(EditAnywhere, Category = "Tent|Shape", meta = (ClampMin = "4", ClampMax = "64"))
	int32 StripeCount = 24;

	/** How many strings of flags and bulbs hang from the top of the roof. */
	UPROPERTY(EditAnywhere, Category = "Tent|Shape", meta = (ClampMin = "0", ClampMax = "32"))
	int32 StrandCount = 12;

	/** How many balloons float along the wall. */
	UPROPERTY(EditAnywhere, Category = "Tent|Shape", meta = (ClampMin = "0", ClampMax = "100"))
	int32 BalloonCount = 28;

	// Look

	/** The material of the canvas, flags and balloons. It needs a colour parameter called "Color". */
	UPROPERTY(EditAnywhere, Category = "Tent|Look")
	TObjectPtr<UMaterialInterface> Material;

	/** A glowing material for the bulbs, with a colour parameter called "Color". Without it the bulbs do not glow. */
	UPROPERTY(EditAnywhere, Category = "Tent|Look")
	TObjectPtr<UMaterialInterface> BulbMaterial;

	UPROPERTY(EditAnywhere, Category = "Tent|Look")
	FLinearColor StripeColorA = FLinearColor(0.6f, 0.03f, 0.03f);

	UPROPERTY(EditAnywhere, Category = "Tent|Look")
	FLinearColor StripeColorB = FLinearColor(0.85f, 0.78f, 0.6f);

	/** The colour of the floor at the bottom of the pit under the carousel. */
	UPROPERTY(EditAnywhere, Category = "Tent|Look")
	FLinearColor PitColor = FLinearColor(0.015f, 0.01f, 0.02f);

	/** The colours of the flags, bulbs and balloons. */
	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Tent|Look")
	TArray<FLinearColor> PartyColors;

	// Lights

	/** How bright the light shining straight down on the carousel is. */
	UPROPERTY(EditAnywhere, Category = "Tent|Lights", meta = (ClampMin = "0"))
	float RingLightIntensity = 700000.f;

	/** How wide the ring light shines, in degrees from straight down. */
	UPROPERTY(EditAnywhere, Category = "Tent|Lights", meta = (ClampMin = "1", ClampMax = "80"))
	float RingLightAngle = 24.f;

	/** How many coloured spotlights sweep across the carousel. */
	UPROPERTY(EditAnywhere, Category = "Tent|Lights", meta = (ClampMin = "0", ClampMax = "8"))
	int32 SweepLightCount = 6;

	UPROPERTY(EditAnywhere, Category = "Tent|Lights", meta = (ClampMin = "0"))
	float SweepLightIntensity = 500000.f;

	/** How fast the spotlights sweep around, in degrees per second. */
	UPROPERTY(EditAnywhere, Category = "Tent|Lights")
	float SweepSpeed = 40.f;

	/** How many times per second the spotlights go through all the colours. */
	UPROPERTY(EditAnywhere, Category = "Tent|Lights", meta = (ClampMin = "0"))
	float ColorCycleSpeed = 0.15f;

private:
	/** Builds everything: canvas, flags, bulbs, balloons and lights. */
	void BuildTent();
	void BuildCanvas();
	void BuildStrands();
	void BuildBalloons();
	void BuildLights();

	/**
	 * Gets a point on a hanging string of flags and bulbs.
	 *
	 * @param StrandIndex Which string
	 * @param Alpha 0 at the top of the roof, 1 at the wall
	 */
	FVector GetStrandPoint(int32 StrandIndex, float Alpha) const;

	/** Makes a material that only differs in colour. */
	UMaterialInstanceDynamic* MakeColoredMaterial(UMaterialInterface* BaseMaterial, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, Category = "Tent")
	TObjectPtr<USceneComponent> Root;

	/** The striped wall and roof, and the floor at the bottom of the pit. */
	UPROPERTY(VisibleAnywhere, Category = "Tent")
	TObjectPtr<UProceduralMeshComponent> Canvas;

	/** The flags, one mesh section per party colour. */
	UPROPERTY(VisibleAnywhere, Category = "Tent")
	TObjectPtr<UProceduralMeshComponent> Bunting;

	/** The bulbs, one set per party colour. */
	UPROPERTY(VisibleAnywhere, Category = "Tent")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BulbSets;

	/** The balloons, one set per party colour. */
	UPROPERTY(VisibleAnywhere, Category = "Tent")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BalloonSets;

	UPROPERTY(VisibleAnywhere, Category = "Tent")
	TObjectPtr<USpotLightComponent> RingLight;

	UPROPERTY(VisibleAnywhere, Category = "Tent")
	TArray<TObjectPtr<USpotLightComponent>> SweepLights;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	/** Where each balloon floats when it is in the middle of its bob, per balloon set. */
	TArray<TArray<FTransform>> BalloonRestTransforms;
};
