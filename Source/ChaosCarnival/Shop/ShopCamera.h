#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "ShopCamera.generated.h"

/**
 * @brief The camera that shows the shop while it is open: it frames the shop stall next to the shop tile and slowly
 * swings around it. Spawned on the shopping player's own machine by UShopTransactionComponent, never replicated.
 *
 * Nothing is set up per shop. The stall is found when the shop opens: the closest actor of the stall class to the
 * shop tile. The camera stands on the tile's side of it, so stalls and shop tiles can be moved freely. A shop
 * without a stall frames the tile itself.
 */
UCLASS(NotPlaceable)
class CHAOSCARNIVAL_API AShopCamera : public ACameraActor
{
	GENERATED_BODY()

public:
	AShopCamera();

	/**
	 * @brief Places the camera to show the shop at ShopTile.
	 * @param ShopTile The shop tile the player is on.
	 * @param Stall The stall next to it, or null to frame the tile itself.
	 * @param ViewFrom Where the player looked from before, used to pick a side when there is no stall.
	 * @param Ignore Actors that may stand in front of the shop without pushing the camera in (e.g. the player's pawn).
	 */
	void Frame(const AActor* ShopTile, const AActor* Stall, const FVector& ViewFrom, const TArray<const AActor*>& Ignore);

	/**
	 * @brief The closest actor of StallClass to Location, within Radius.
	 * @return The stall, or null if there is none that close.
	 */
	static AActor* FindNearestStall(const UWorld* World, const FVector& Location, float Radius, UClass* StallClass);

	virtual void Tick(float DeltaSeconds) override;

	/** @brief How far the camera stands from the stall, in cm. */
	UPROPERTY(EditAnywhere, Category="Shop Camera", meta=(ClampMin="100"))
	float Distance = 650.f;

	/** @brief How far above the middle of the stall the camera stands, in cm. */
	UPROPERTY(EditAnywhere, Category="Shop Camera")
	float Height = 170.f;

	/** @brief The camera starts this many degrees to the side of the stall's front... */
	UPROPERTY(EditAnywhere, Category="Shop Camera")
	float StartAngle = 28.f;

	/** @brief ...and swings this many degrees around it while the shop is open. */
	UPROPERTY(EditAnywhere, Category="Shop Camera")
	float SwingAngle = 22.f;

	/** @brief Seconds the swing takes. It slows down towards the end. */
	UPROPERTY(EditAnywhere, Category="Shop Camera", meta=(ClampMin="0.1"))
	float SwingSeconds = 8.f;

	/** @brief How far the shop sits left of the screen's middle, so the shop menu on the right doesn't cover it. 0 = centred. */
	UPROPERTY(EditAnywhere, Category="Shop Camera", meta=(ClampMin="0", ClampMax="0.6"))
	float ScreenOffset = 0.3f;

	/** @brief How much closer the camera gets during the swing (0.1 = 10% closer). */
	UPROPERTY(EditAnywhere, Category="Shop Camera", meta=(ClampMin="0", ClampMax="0.5"))
	float PushIn = 0.12f;

private:
	/** @brief Moves the camera to its spot for this point in the swing, pulled in if something blocks the view. */
	void UpdateShot();

	FVector Focus = FVector::ZeroVector;
	/** @brief Flat direction from the focus towards the shop tile: the front of the shop. */
	FVector Front = FVector::ForwardVector;
	float Elapsed = 0.f;
	float FocusRadius = 0.f;

	/** @brief Actors the view may pass through: the stall, the tile and the player's pawn. */
	TArray<TWeakObjectPtr<const AActor>> IgnoredActors;
};
