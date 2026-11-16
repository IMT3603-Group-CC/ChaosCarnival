#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckShootingBooth.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class UTextRenderComponent;

/** The booth's groups of shapes. Defined in DuckShootingBooth.cpp. */
enum class EBoothPart : uint8;

/**
 * The carnival booth around the Duck Shooting ducks, built from simple shapes. A dark, purple night carnival.
 *
 * It has a striped counter, striped posts, purple curtains, a crooked sign with blinking bulbs and flags,
 * purple mist around the ducks, and a night sky with a moon, a turning Ferris wheel and a grinning jester.
 * A dark tent around it all keeps the board's sunlight out, so only the booth's own colored lights light it.
 * Now and then the jester shuts its eyes.
 *
 * Place it at the same spot as the DuckShootingMinigame actor (players stand at X = 0 and look along +X).
 * Nothing in it blocks shots.
 */
UCLASS()
class CHAOSCARNIVAL_API ADuckShootingBooth : public AActor
{
	GENERATED_BODY()

public:
	ADuckShootingBooth();

	/** Turns the Ferris wheel. */
	virtual void Tick(float DeltaSeconds) override;

	/** Builds the booth in the editor, so it can be seen while placing it. */
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	/** Builds the booth again in the game and starts the bulbs blinking. */
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Places every shape and sets the colors, sign and lights. */
	void BuildBooth();

	void BuildTent();
	void BuildCounter();
	void BuildFrame();
	void BuildCurtains();
	void BuildScenery();
	void BuildJester();
	void BuildWheel();

	/**
	 * Adds one shape to a group.
	 *
	 * @param Part The group, which decides the shape's mesh and color
	 * @param Center Where the middle of the shape is
	 * @param Size How big the shape is along its own X, Y and Z
	 * @param Rotation How the shape is turned
	 */
	void Add(EBoothPart Part, const FVector& Center, const FVector& Size, const FQuat& Rotation = FQuat::Identity);

	/**
	 * Adds a straight bar between two points.
	 *
	 * @param Part The group, which must be made of cubes
	 * @param From Where the bar starts
	 * @param To Where the bar ends
	 * @param Thickness How thick the bar is
	 */
	void AddBar(EBoothPart Part, const FVector& From, const FVector& To, float Thickness);

	/** Changes the color of every shape in a group. */
	void SetColor(EBoothPart Part, const FLinearColor& Color);

	/** Swaps which half of the bulbs is lit. Now and then it also shuts the jester's eyes. */
	void BlinkBulbs();

	/** The big text on the sign. */
	UPROPERTY(EditAnywhere, Category = "Booth")
	FText Title;

	/** The smaller text above the title. */
	UPROPERTY(EditAnywhere, Category = "Booth")
	FText Subtitle;

	/** How bright the colored lights are. Raise it if the booth is too dark. */
	UPROPERTY(EditAnywhere, Category = "Booth", meta = (ClampMin = "0", Units = "cd"))
	float LightIntensity = 200.f;

	/** How strongly the bulbs, the moon, the jester's eyes and the Ferris wheel shine. */
	UPROPERTY(EditAnywhere, Category = "Booth", meta = (ClampMin = "0", Units = "cd"))
	float GlowIntensity = 7000.f;

	/** How often the bulbs blink. */
	UPROPERTY(EditAnywhere, Category = "Booth", meta = (ClampMin = "0.05", Units = "s"))
	float BlinkInterval = 0.4f;

	/** How fast the Ferris wheel turns. */
	UPROPERTY(EditAnywhere, Category = "Booth", meta = (Units = "deg/s"))
	float WheelSpeed = 25.f;

	UPROPERTY(VisibleAnywhere, Category = "Booth")
	TObjectPtr<USceneComponent> Root;

	/** The middle of the Ferris wheel, which turns. */
	UPROPERTY(VisibleAnywhere, Category = "Booth")
	TObjectPtr<USceneComponent> WheelPivot;

	/** The booth's shapes, one group for each EBoothPart. Every shape in a group has the same mesh and color. */
	UPROPERTY(VisibleAnywhere, Category = "Booth")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Shapes;

	/** Each group's material, to change its color. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ShapeMaterials;

	UPROPERTY(VisibleAnywhere, Category = "Booth")
	TObjectPtr<UTextRenderComponent> TitleText;

	UPROPERTY(VisibleAnywhere, Category = "Booth")
	TObjectPtr<UTextRenderComponent> SubtitleText;

	/** Colored lights in and around the booth. */
	UPROPERTY(VisibleAnywhere, Category = "Booth")
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	/** Lights only the shapes that should shine in the dark, such as the bulbs and the moon. */
	UPROPERTY(VisibleAnywhere, Category = "Booth")
	TObjectPtr<UPointLightComponent> GlowLight;

	/** The engine's basic shape material, which has a Color setting. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	/** True while the second half of the bulbs are the lit ones. */
	bool bBulbsSwapped = false;

	FTimerHandle BlinkTimer;
};
