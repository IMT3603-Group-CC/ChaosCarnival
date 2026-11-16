#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CarouselPlatform.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;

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
 * A centre disc with rings around it, painted in carnival stripes. Once started, it spins and the rings fall away
 * one by one from the outside in. Each ring blinks first as a warning, then drops, and anyone standing on it falls.
 * The centre disc never falls.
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

	/** Gets the radius of the floor that is still standing, in cm. */
	UFUNCTION(BlueprintPure, Category = "Carousel")
	float GetStandingRadius() const;

	/** Fired on the server and on every player's machine when a ring starts to fall. */
	UPROPERTY(BlueprintAssignable, Category = "Carousel")
	FCarouselRingDropped OnRingDropped;

	/** Builds the floor, so it shows in the editor and updates when the settings change. */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Spins the carousel and updates the rings. */
	virtual void Tick(float DeltaSeconds) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The most rings the carousel can have around its centre disc. */
	static constexpr int32 MaxRings = 5;

protected:
	/** Builds the floor, and starts the carousel by itself when the level is played on its own. */
	virtual void BeginPlay() override;

	// Shape

	/** How many rings are around the centre disc. These are the ones that fall. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Shape", meta = (ClampMin = "1", ClampMax = "5"))
	int32 RingCount = 3;

	/** The radius of the centre disc, which never falls. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Shape", meta = (ClampMin = "50", Units = "cm"))
	float CentreRadius = 250.f;

	/** How wide each ring is. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Shape", meta = (ClampMin = "50", Units = "cm"))
	float RingWidth = 200.f;

	/** How thick the floor is. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Shape", meta = (ClampMin = "1", Units = "cm"))
	float Thickness = 40.f;

	/** How many coloured stripes go around each ring. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Shape", meta = (ClampMin = "4", ClampMax = "64"))
	int32 StripeCount = 16;

	// Look

	/** The material of the floor. It needs a colour parameter called "Color". */
	UPROPERTY(EditAnywhere, Category = "Carousel|Look")
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category = "Carousel|Look")
	FLinearColor StripeColorA = FLinearColor(0.75f, 0.04f, 0.04f);

	UPROPERTY(EditAnywhere, Category = "Carousel|Look")
	FLinearColor StripeColorB = FLinearColor(0.9f, 0.82f, 0.62f);

	/** The colour a ring blinks in before it falls. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Look")
	FLinearColor WarningColor = FLinearColor(1.f, 0.75f, 0.f);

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

	/** When the level is played on its own (no Minigame Manager), the carousel starts by itself after this long. */
	UPROPERTY(EditAnywhere, Category = "Carousel|Timing", meta = (ClampMin = "0", Units = "s"))
	float TestStartDelay = 3.f;

private:
	/** Makes the meshes, colours and collision of the centre disc and the rings. */
	void BuildFloors();

	/** Makes one floor piece: the centre disc (inner radius 0) or a ring. */
	void BuildFloor(int32 FloorIndex, float InnerRadius, float OuterRadius);

	/** Moves, blinks, drops or hides a ring to match how long it is until it falls. */
	void UpdateRing(int32 RingIndex, double TimeSinceDrop);

	/** Sets the colours of a floor piece: its stripes, or all warning colour. */
	void SetFloorColors(int32 FloorIndex, bool bWarning);

	/** When a ring falls, in server time. Rings fall from the outside in. */
	double GetDropTime(int32 RingIndex) const;

	/** The server's clock, the same on every machine. */
	double GetServerTime() const;

	/** True if the level was loaded by a Minigame Manager, false if it is played on its own. */
	bool HasMinigameManager() const;

	UPROPERTY(VisibleAnywhere, Category = "Carousel")
	TObjectPtr<USceneComponent> Root;

	/** Index 0 is the centre disc, 1 the ring next to it, and so on outwards. */
	UPROPERTY(VisibleAnywhere, Category = "Carousel")
	TArray<TObjectPtr<UProceduralMeshComponent>> Floors;

	/** Two per floor piece: stripe colour A, then stripe colour B. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FloorMaterials;

	/** When the carousel started, in server time. Below 0 until it starts. */
	UPROPERTY(Replicated)
	double StartTime = -1.0;

	/** The carousel's rotation before it started spinning. */
	FRotator StartRotation = FRotator::ZeroRotator;

	/** What each ring is showing on this machine. Index 0, the centre disc, is always solid. */
	TArray<ECarouselRingState> RingStates;

	/** Whether each floor piece is showing the warning colour. */
	TArray<bool> WarningShown;

	FTimerHandle TestStartTimer;
};
