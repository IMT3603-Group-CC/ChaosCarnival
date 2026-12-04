#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CarouselPlatform.generated.h"

class UMaterialInterface;
class UStaticMeshComponent;

/**
 * Fired on the server and on every player's machine when a ring starts to fall.
 *
 * @param RingIndex The ring that fell. 1 is the ring next to the centre disc.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FCarouselRingDropped,
	int32,
	RingIndex
);

/** What a ring is doing right now. */
enum class ECarouselRingState : uint8
{
	// Players can stand on it
	Solid,
	// Blinking, about to fall
	Warning,
	// Dropping away; players on it fall too
	Falling,
	// Gone
	Gone
};

/**
 * The spinning floor of the Shrinking Carousel minigame.
 *
 * A centre disc with rings around it; BP_CarouselPlatform gives them their meshes. Once started, it spins and the
 * rings fall away one by one from the outside in. Each ring blinks first as a warning, then drops, and anyone
 * standing on it falls. The centre disc never falls.
 *
 * Only the start time is sent over the network. Every machine works out the spin and the falling rings from the
 * server's clock, so everyone sees the same carousel without sending its rotation every frame.
 */
UCLASS()
class CHAOSCARNIVAL_API ACarouselPlatform : public AActor
{
	GENERATED_BODY()

public:
	ACarouselPlatform();

	/** Starts spinning and dropping rings. Only works on the server, and only once. */
	UFUNCTION(BlueprintCallable, Category = "Carousel")
	void StartCarousel();

	/** True once the carousel has started. */
	UFUNCTION(BlueprintPure, Category = "Carousel")
	bool IsRunning() const { return StartTime >= 0.0; }

	/** Gets how many rings have not started falling yet, not counting the centre disc. */
	UFUNCTION(BlueprintPure, Category = "Carousel")
	int32 GetRingsLeft() const;

	/** Gets the seconds until the next ring falls, or -1 if the carousel has not started or no rings are left. */
	UFUNCTION(BlueprintPure, Category = "Carousel")
	float GetTimeUntilNextDrop() const;

	/** Fired on the server and on every player's machine when a ring starts to fall. */
	UPROPERTY(BlueprintAssignable, Category = "Carousel")
	FCarouselRingDropped OnRingDropped;

	/** Spins the carousel and updates the rings. */
	virtual void Tick(float DeltaSeconds) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The most rings the carousel can have around its centre disc. */
	static constexpr int32 MaxRings = 5;

protected:
	/** Gets the rings ready. The minigame starts the carousel. */
	virtual void BeginPlay() override;

	/** The material a ring blinks in before it falls. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Look")
	TObjectPtr<UMaterialInterface> WarningMaterial;

	// Timing

	/** How fast the carousel spins, in degrees per second. Negative spins the other way. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Timing")
	float SpinSpeed = 15.f;

	/** How long after the start the outer ring falls. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Timing", meta = (ClampMin = "0", Units = "s"))
	float FirstDropDelay = 12.f;

	/** How long after one ring falls the next one falls. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Timing", meta = (ClampMin = "0", Units = "s"))
	float DropInterval = 12.f;

	/** How long a ring blinks before it falls. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Timing", meta = (ClampMin = "0", Units = "s"))
	float WarningTime = 3.f;

	/** How long a falling ring stays visible while it drops. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Timing", meta = (ClampMin = "0.1", Units = "s"))
	float FallTime = 1.5f;

private:
	/** Moves, blinks, drops or hides a ring to match how long it is until it falls. */
	void UpdateRing(int32 RingIndex, double TimeSinceDrop);

	/** Shows a floor piece all in the warning material, or back in its own materials. */
	void ShowWarning(int32 FloorIndex, bool bWarning);

	/** How many rings there are around the centre disc: Ring1 onwards, up to the first one without a mesh. */
	int32 GetRingCount() const;

	/** When a ring falls, in server time. Rings fall from the outside in. */
	double GetDropTime(int32 RingIndex) const;

	/** The server's clock, the same on every machine. */
	double GetServerTime() const;

	UPROPERTY(VisibleAnywhere, Category = "Carousel")
	TObjectPtr<USceneComponent> Root;

	/**
	 * Index 0 is the centre disc, 1 the ring next to it, and so on outwards. Their meshes need collision players can
	 * stand on, and no override materials, since a blinking ring is put back in its mesh's own materials.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Carousel")
	TArray<TObjectPtr<UStaticMeshComponent>> Floors;

	/** When the carousel started, in server time. Below 0 until it starts. */
	UPROPERTY(Replicated)
	double StartTime = -1.0;

	/** The carousel's rotation before it started spinning. */
	FRotator StartRotation = FRotator::ZeroRotator;

	/** What each ring is showing on this machine. Index 0, the centre disc, is always solid. */
	TArray<ECarouselRingState> RingStates;

	/** Whether each floor piece is showing the warning material. */
	TArray<bool> WarningShown;
};
