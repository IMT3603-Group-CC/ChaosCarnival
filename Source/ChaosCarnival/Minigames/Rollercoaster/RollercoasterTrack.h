#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RollercoasterTrack.generated.h"

class USplineComponent;
class USplineMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/**
 * A rollercoaster track laid out with a spline.
 *
 * Place one in the level and shape it by dragging the spline points in the viewport
 * (Alt-drag a point to add one). Rotate a point around the track direction to bank the track there.
 * The track mesh is repeated along the spline automatically. Any mesh works: it is bent to follow the spline,
 * so a short straight piece of track pointing along its X axis looks best.
 *
 * The track only shows where the cart goes. It does not move anything itself; see ARollercoasterCart.
 */
UCLASS()
class CHAOSCARNIVAL_API ARollercoasterTrack : public AActor
{
	GENERATED_BODY()

public:
	ARollercoasterTrack();

	/** Gets the spline the cart follows. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	USplineComponent* GetSpline() const { return Spline; }

	/** Gets the length of the track in cm. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetTrackLength() const;

	/** True if the track is a closed loop, so the end joins the start. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	bool IsClosedLoop() const;

protected:
	/** Rebuilds the track mesh whenever the spline or settings change in the editor. */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Builds the track mesh in the game. The pieces aren't saved with the level, so they are made again here. */
	virtual void BeginPlay() override;

	/** The mesh repeated along the track. Should point along its X axis. Leave empty for a plain bar. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look")
	TObjectPtr<UStaticMesh> TrackMesh;

	/** Material for the track mesh. Leave empty to use the mesh's own. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look")
	TObjectPtr<UMaterialInterface> TrackMaterial;

	/** Scales the track mesh's width (Y) and height (Z). */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look")
	FVector2D TrackMeshScale = FVector2D(1.f, 1.f);

	/**
	 * How long each piece of track is, in cm. 0 uses the mesh's own length.
	 * The pieces are stretched slightly so they fit the track exactly.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look", meta = (ClampMin = "0", Units = "cm"))
	float SegmentLength = 0.f;

	/** Whether the cart and players collide with the track mesh. Off by default, since the cart moves through it. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look")
	bool bTrackCollision = false;

private:
	/** Removes the old track pieces and lays new ones along the spline. */
	void RebuildTrackMesh();

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster")
	TObjectPtr<USplineComponent> Spline;

	/** The generated track pieces. Rebuilt from the spline, never saved. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> TrackPieces;
};
