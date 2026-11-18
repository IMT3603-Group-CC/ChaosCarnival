#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RollercoasterTrack.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class USplineComponent;
class USplineMeshComponent;
class UStaticMesh;

/**
 * A rollercoaster track laid out with a spline.
 *
 * Place one in the level and shape it by dragging the spline points in the viewport
 * (Alt-drag a point to add one). Rotate a point around the track direction to bank the track there.
 *
 * The track is built along the spline automatically: two rails, cross ties under them, and support pillars
 * down to the ground. Out of the box it uses the engine's basic shapes with the board map's carnival materials
 * (gold rails, iron ties, purple pillars); set your own meshes and materials under Look to restyle it.
 * The spline itself runs along the middle, between the rails.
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
	/** Rebuilds the track whenever the spline or settings change in the editor. */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Builds the track in the game. The pieces aren't saved with the level, so they are made again here. */
	virtual void BeginPlay() override;

	// Rails

	/** The rail mesh, bent along the track. Leave empty for a cylinder. A custom mesh should point along its X axis. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Rails")
	TObjectPtr<UStaticMesh> RailMesh;

	/** Material for the rails. Leave empty to use RailColor. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Rails")
	TObjectPtr<UMaterialInterface> RailMaterial;

	/** The rails' colour when no material is set. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Rails")
	FLinearColor RailColor = FLinearColor(0.56f, 0.27f, 0.045f);

	/** Distance between the two rails, centre to centre. Matches the wheels of SM_CoasterCart. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Rails", meta = (ClampMin = "0", Units = "cm"))
	float RailGauge = 145.f;

	/** Thickness of each rail. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Rails", meta = (ClampMin = "0.1", Units = "cm"))
	float RailRadius = 6.f;

	/** Length of each bent rail piece. Shorter is smoother in tight curves but makes more pieces. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Rails", meta = (ClampMin = "10", Units = "cm"))
	float RailSegmentLength = 100.f;

	// Ties

	/** The cross tie mesh. Leave empty for a box. A custom mesh should be centred, with X along the track and Y across it. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Ties")
	TObjectPtr<UStaticMesh> TieMesh;

	/** Material for the ties. Leave empty to use TieColor. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Ties")
	TObjectPtr<UMaterialInterface> TieMaterial;

	/** The ties' colour when no material is set. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Ties")
	FLinearColor TieColor = FLinearColor(0.025f, 0.035f, 0.045f);

	/** Distance between ties along the track. 0 turns ties off. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Ties", meta = (ClampMin = "0", Units = "cm"))
	float TieSpacing = 90.f;

	/** Size of each tie: X along the track, Y across it (should be wider than RailGauge), Z thickness. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Ties")
	FVector TieSize = FVector(14.f, 175.f, 8.f);

	// Pillars

	/** The pillar mesh. Leave empty for a cylinder. A custom mesh should be centred and 100 cm tall along Z. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Pillars")
	TObjectPtr<UStaticMesh> PillarMesh;

	/** Material for the pillars. Leave empty to use PillarColor. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Pillars")
	TObjectPtr<UMaterialInterface> PillarMaterial;

	/** The pillars' colour when no material is set. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Pillars")
	FLinearColor PillarColor = FLinearColor(0.075f, 0.012f, 0.12f);

	/** Distance between pillars along the track. 0 turns pillars off. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Pillars", meta = (ClampMin = "0", Units = "cm"))
	float PillarSpacing = 600.f;

	/** Thickness of each pillar. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Pillars", meta = (ClampMin = "1", Units = "cm"))
	float PillarRadius = 15.f;

	/** No pillar where the track is closer to the ground than this. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Pillars", meta = (ClampMin = "0", Units = "cm"))
	float MinPillarHeight = 60.f;

	/** How far down to look for the ground. Where nothing is found, there is no pillar. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Pillars", meta = (ClampMin = "0", Units = "cm"))
	float MaxPillarHeight = 5000.f;

	// Extra

	/** Optional extra mesh bent along the middle of the track, for example a centre spine tube. Should point along its X axis. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Extra")
	TObjectPtr<UStaticMesh> TrackMesh;

	/** Material for the extra mesh. Leave empty to use the mesh's own. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Extra")
	TObjectPtr<UMaterialInterface> TrackMaterial;

	/** Scales the extra mesh's width (Y) and height (Z). */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look|Extra")
	FVector2D TrackMeshScale = FVector2D(1.f, 1.f);

	/** Whether the cart and players collide with the track. Off by default, since the cart rides on top of it. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Look")
	bool bTrackCollision = false;

public:
	/**
	 * Removes the old track pieces and builds new ones along the spline.
	 * Happens by itself when the track changes; call it when something under the track changes, so the pillars reach the new ground.
	 */
	UFUNCTION(CallInEditor, Category = "Rollercoaster")
	void RebuildTrack();

private:

	/** Removes everything RebuildTrack made. */
	void ClearTrack();

	/** Lays the two rails along the spline. */
	void BuildRails();

	/** Lays the optional extra mesh along the middle of the spline. */
	void BuildExtraMesh();

	/** Places the cross ties. */
	void BuildTies();

	/** Places pillars from the track down to the ground. */
	void BuildPillars();

	/**
	 * Lays one mesh along the spline as a chain of bent pieces.
	 *
	 * @param Mesh The mesh to bend
	 * @param Material Its material, or nullptr for the mesh's own
	 * @param ForwardAxis The mesh's axis that points along the track
	 * @param CrossScale How much to scale the mesh across the track
	 * @param SideOffset How far right of the spline to lay it (negative is left)
	 * @param PieceLength About how long each piece should be
	 */
	void AddBentMesh(UStaticMesh* Mesh, UMaterialInterface* Material, uint8 ForwardAxis, const FVector2D& CrossScale, float SideOffset, float PieceLength);

	/** Makes an instanced mesh component for many copies of one mesh. */
	UInstancedStaticMeshComponent* AddInstancedMesh(UStaticMesh* Mesh, UMaterialInterface* Material);

	/** Gets the material to use: the custom one if set, otherwise the basic shape material in the given colour. */
	UMaterialInterface* GetMaterial(UMaterialInterface* Custom, const FLinearColor& Color);

	/** Applies the shared settings (collision, mobility) and registers a generated component. */
	void FinishComponent(UPrimitiveComponent* Component);

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster")
	TObjectPtr<USplineComponent> Spline;

	/** Everything generated along the track. Rebuilt from the spline, never saved. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> Generated;
};
