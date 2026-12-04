#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RollercoasterScenery.generated.h"

class ARollercoasterTrack;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * One kind of thing scattered over the island, for example trees or grass.
 */
USTRUCT(BlueprintType)
struct FRollercoasterSceneryLayer
{
	GENERATED_BODY()

	/** What to scatter. */
	UPROPERTY(EditAnywhere, Category = "Scenery")
	TObjectPtr<UStaticMesh> Mesh;

	/** How many to place. Fewer may fit if the clearance is large. */
	UPROPERTY(EditAnywhere, Category = "Scenery", meta = (ClampMin = "0", ClampMax = "5000"))
	int32 Count = 0;

	/** Random size range. 1 is the mesh's own size. */
	UPROPERTY(EditAnywhere, Category = "Scenery")
	FVector2D ScaleRange = FVector2D(0.8f, 1.2f);

	/** How far from the track (sideways) they must stay, so they don't poke through the ride. */
	UPROPERTY(EditAnywhere, Category = "Scenery", meta = (ClampMin = "0", Units = "cm"))
	float TrackClearance = 0.f;

	/** Where on the island they go, as a fraction of its radius: 0 is the middle, 1 the edge. */
	UPROPERTY(EditAnywhere, Category = "Scenery")
	FVector2D RadiusRange = FVector2D(0.f, 0.95f);

	/** Whether riders and players bump into them. */
	UPROPERTY(EditAnywhere, Category = "Scenery")
	bool bCollision = false;

	/**
	 * Groups them into this many clumps (groves of trees, patches of grass) instead of spreading them evenly.
	 * 0 spreads them evenly.
	 */
	UPROPERTY(EditAnywhere, Category = "Scenery", meta = (ClampMin = "0", ClampMax = "200"))
	int32 ClusterCount = 0;

	/** How far a clump spreads from its middle. Most land near the middle, fewer towards the edge. */
	UPROPERTY(EditAnywhere, Category = "Scenery", meta = (EditCondition = "ClusterCount > 0", ClampMin = "0", Units = "cm"))
	float ClusterRadius = 1000.f;
};

/**
 * Natural surroundings for the rollercoaster: an island of ground under the track, water around it,
 * and trees, rocks, grass and flowers scattered over it.
 * The meshes, materials and scatter layers are set in BP_RollercoasterScenery, using the board map's forest pack.
 *
 * Place BP_RollercoasterScenery under the track and pick the Track. The island's top is at the actor's height, and by default
 * it grows to fit the whole track. Everything is rebuilt whenever the actor, its settings or the track change,
 * and the same Seed always gives the same layout. Trees and rocks keep clear of the track.
 */
UCLASS()
class CHAOSCARNIVAL_API ARollercoasterScenery : public AActor
{
	GENERATED_BODY()

public:
	ARollercoasterScenery();

	/** Builds everything again. Happens by itself when settings change; use it after reshaping the track. */
	UFUNCTION(CallInEditor, Category = "Scenery")
	void Rebuild();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** The track to build around. Trees and rocks keep clear of it, and the island grows to fit it. */
	UPROPERTY(EditInstanceOnly, Category = "Scenery")
	TObjectPtr<ARollercoasterTrack> Track;

	/** Change to get a different random layout. */
	UPROPERTY(EditAnywhere, Category = "Scenery")
	int32 Seed = 1337;

	// Ground

	/** The island mesh, stretched to the island's size. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Ground")
	TObjectPtr<UStaticMesh> GroundMesh;

	/** Grow the island to fit the track, plus GroundMargin. Off uses GroundRadius. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Ground")
	bool bFitToTrack = true;

	/** Extra ground around the track when fitting to it. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Ground", meta = (EditCondition = "bFitToTrack", ClampMin = "0", Units = "cm"))
	float GroundMargin = 2000.f;

	/** The island's radius when not fitting to the track. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Ground", meta = (EditCondition = "!bFitToTrack", ClampMin = "100", Units = "cm"))
	float GroundRadius = 6000.f;

	/** Stretches the island's height. Below 1 makes it flatter, so less cliff shows at the edge. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Ground", meta = (ClampMin = "0.01"))
	float GroundHeightScale = 1.f;

	// Water

	/** Shows water around the island. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Water")
	bool bWater = true;

	/** A flat mesh for the water, stretched to WaterSize. For example the engine's Plane. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Water", meta = (EditCondition = "bWater"))
	TObjectPtr<UStaticMesh> WaterMesh;

	/** The water material. Leave empty to use the mesh's own. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Water", meta = (EditCondition = "bWater"))
	TObjectPtr<UMaterialInterface> WaterMaterial;

	/** How far below the island's top the water is. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Water", meta = (EditCondition = "bWater", Units = "cm"))
	float WaterDepth = 60.f;

	/** How far the water reaches, as a multiple of the island's radius. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Water", meta = (EditCondition = "bWater", ClampMin = "1"))
	float WaterSize = 4.f;

	// Scattered things

	/** Everything scattered over the island, one entry per kind. */
	UPROPERTY(EditAnywhere, Category = "Scenery|Scatter")
	TArray<FRollercoasterSceneryLayer> ScatterLayers;

private:
	void Clear();

	/** Gets the island's radius: fitted to the track, or GroundRadius. */
	float GetIslandRadius() const;

	void BuildGround(float Radius);
	void BuildWater(float Radius);
	void BuildLayer(const FRollercoasterSceneryLayer& Layer, float Radius, FRandomStream& Random);

	/**
	 * Finds the island's surface under a point.
	 *
	 * @param Location The point, in world space (only X and Y are used)
	 * @param OutHeight The surface height, if found
	 * @return true if there is ground there
	 */
	bool FindGroundHeight(const FVector& Location, float& OutHeight) const;

	/** Gets how far a point is from the nearest part of the track, sideways (ignoring height). */
	float GetDistanceToTrack(const FVector& Location) const;

	/** Samples the track seen from above, for GetDistanceToTrack. */
	void SampleTrack();

	/** The track seen from above: points along it, close enough together to treat as straight lines between them. */
	TArray<FVector2D> TrackSamples;

	/** Registers a generated component and remembers it, so the next rebuild removes it. */
	void FinishComponent(UPrimitiveComponent* Component);

	UPROPERTY(VisibleAnywhere, Category = "Scenery")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ground;

	/** Everything generated. Rebuilt from the settings, never saved. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> Generated;
};
