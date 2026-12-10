#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RollercoasterCart.generated.h"

class ARollercoasterTrack;
class UAudioComponent;
class UCameraComponent;
class USoundBase;
class USpringArmComponent;
class UStaticMeshComponent;

/**
 * Delegate fired on the server when the cart reaches the end of the track.
 *
 * @param Cart The cart that finished
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRollercoasterRideFinished, ARollercoasterCart*, Cart);

/**
 * A rollercoaster cart that rides along an ARollercoasterTrack.
 *
 * Speed comes from the track's shape: the cart speeds up going down and slows down going up,
 * a chain lift keeps it at MinSpeed on climbs it couldn't make on its own, and it never goes faster than MaxSpeed.
 * The whole ride is worked out in advance from the track, so it always takes the same time (GetRideDuration).
 *
 * Multiplayer: the server calls StartRide, and only the start time is sent to the other machines.
 * Each machine moves its own copy of the cart from that time, so every player sees the same ride without
 * the cart's position being sent every frame.
 *
 * Sounds follow the ride on every machine: a rumble and wind that grow with speed, a clack for every tooth of
 * the chain lift, a click at every rail joint, a squeal through hard turns, and the release and brakes at
 * the start and end. They are worked out from the cart's own movement, so nothing extra is sent.
 *
 * Place it in the level and pick its Track. It snaps to the start of the track in the editor.
 */
UCLASS()
class CHAOSCARNIVAL_API ARollercoasterCart : public AActor
{
	GENERATED_BODY()

public:
	ARollercoasterCart();

	/**
	 * Server only: starts the ride from the start of the track.
	 *
	 * @param Delay Seconds to wait before the cart starts moving, for example for a countdown
	 */
	UFUNCTION(BlueprintCallable, Category = "Rollercoaster")
	void StartRide(float Delay = 0.f);

	/** Server only: stops the ride and puts the cart back at the start of the track. */
	UFUNCTION(BlueprintCallable, Category = "Rollercoaster")
	void ResetRide();

	/** True from when the cart starts moving until it reaches the end of the track. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	bool IsRiding() const;

	/** True once the cart has reached the end of the track. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	bool HasFinishedRide() const;

	/** Gets how long the whole ride takes, in seconds. Use it for the minigame's time limit. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetRideDuration() const { return RideDuration; }

	/** Gets the seconds since the cart started moving, or a negative number during the start delay. 0 before the ride starts. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetRideTime() const;

	/** Gets how far through the ride the cart is, from 0 to 1. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetRideProgress() const;

	/** Gets how far along the track the cart is, in cm. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetDistanceAlongTrack() const { return CurrentDistance; }

	/**
	 * Gets how steep the track is where the cart is: the up part of the track's direction,
	 * from 1 (straight up) through 0 (level) to -1 (straight down). 0 if there is no track.
	 */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetTrackSlope() const;

	/** Gets the cart's speed along the track, in cm/s. 0 when not moving. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetCurrentSpeed() const;

	/** True while the chain lift is pulling the cart up a climb it couldn't make on its own. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	bool IsOnChainLift() const;

	/**
	 * Gets how hard the cart is being pushed sideways by the turn it is in, in g (1 g is the pull of gravity).
	 * 0 on straight track and when not moving.
	 */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	float GetLateralG() const;

	/** Gets the track the cart rides on. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	ARollercoasterTrack* GetTrack() const { return Track; }

	/** Gets how many seats the cart has. */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	int32 GetNumSeats() const { return Seats.Num(); }

	/**
	 * Gets where a rider sits, relative to the cart. Attach riders to the cart's root with this as their relative transform.
	 *
	 * @param SeatIndex 0 for the first seat
	 * @return The seat's transform relative to the cart, or identity if there is no such seat
	 */
	UFUNCTION(BlueprintPure, Category = "Rollercoaster")
	FTransform GetSeatTransform(int32 SeatIndex) const;

	/** Fired on the server when the cart reaches the end of the track. */
	UPROPERTY(BlueprintAssignable, Category = "Rollercoaster")
	FRollercoasterRideFinished OnRideFinished;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The track to ride on. */
	UPROPERTY(EditInstanceOnly, Category = "Rollercoaster")
	TObjectPtr<ARollercoasterTrack> Track;

	/** Starts the ride by itself when the game starts. Handy for trying out a track; the minigame starts it otherwise. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Testing")
	bool bAutoStart = false;

	/** Seconds after the game starts before an auto-started ride begins. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Testing", meta = (EditCondition = "bAutoStart", ClampMin = "0", Units = "s"))
	float AutoStartDelay = 2.f;

	/** Switches every local player's view to the cart's camera when the ride starts. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster")
	bool bViewFromCart = true;

	/** The speed the cart leaves the station with, in cm/s. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Speed", meta = (ClampMin = "0", Units = "cm/s"))
	float StartSpeed = 600.f;

	/** The chain lift speed: the cart never goes slower than this, so it can always get up a hill. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Speed", meta = (ClampMin = "1", Units = "cm/s"))
	float MinSpeed = 800.f;

	/** The cart never goes faster than this. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Speed", meta = (ClampMin = "1", Units = "cm/s"))
	float MaxSpeed = 4000.f;

	/** How strongly the cart speeds up going down and slows going up. Real gravity is 980. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Speed", meta = (ClampMin = "0", Units = "CentimetersPerSecondSquared"))
	float Gravity = 980.f;

	/** How quickly the cart loses speed on its own, from friction and air. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Speed", meta = (ClampMin = "0", Units = "CentimetersPerSecondSquared"))
	float Friction = 40.f;

	/**
	 * How far above the middle of the rails the bottom of the cart is, in cm.
	 * The default is the track's rail radius, so the wheels of SM_CoasterCart sit on top of the rails.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster", meta = (Units = "cm"))
	float HeightAboveTrack = 6.f;

	/** Where the riders sit, relative to the cart. Drag them in the viewport. One per player. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster", meta = (MakeEditWidget))
	TArray<FTransform> Seats;

	// Sound

	/**
	 * Volume of all the ride sounds together. Kept low by default: Scream Coaster scores screams through
	 * the microphone, and a player without headphones shouldn't score from the ride's own noise.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound", meta = (ClampMin = "0", ClampMax = "2"))
	float RideVolume = 0.5f;

	/** Wheels rolling on the rails, looped. Louder and higher the faster the cart goes. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound")
	TSoftObjectPtr<USoundBase> RumbleSound;

	/** The rumble's volume at top speed, before RideVolume. It is about a third of this at the chain lift's speed. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound", meta = (ClampMin = "0", ClampMax = "3"))
	float RumbleVolume = 1.4f;

	/** Air rushing past, looped. Only heard at speed. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound")
	TSoftObjectPtr<USoundBase> WindSound;

	/** Wheels squealing, looped. Heard through hard turns. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound")
	TSoftObjectPtr<USoundBase> ScreechSound;

	/** One tooth of the chain lift catching the cart. Played every LiftClackSpacing while on the lift. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound")
	TSoftObjectPtr<USoundBase> LiftClackSound;

	/** A wheel going over a rail joint. Played every RailClickSpacing off the lift. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound")
	TSoftObjectPtr<USoundBase> RailClickSound;

	/** Played as the cart leaves the station. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound")
	TSoftObjectPtr<USoundBase> ReleaseSound;

	/** Played as the cart brakes at the end of the track. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound")
	TSoftObjectPtr<USoundBase> BrakeSound;

	/** Track between chain lift clacks. Smaller clacks faster: at the default MinSpeed, 160 cm is 5 a second. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound", meta = (ClampMin = "1", Units = "cm"))
	float LiftClackSpacing = 160.f;

	/** Track between rail joints. Each joint clicks under the front wheels, then the back ones. 0 turns them off. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound", meta = (ClampMin = "0", Units = "cm"))
	float RailClickSpacing = 400.f;

	/**
	 * Distance from the cart's front wheels to its back wheels. The back wheels click over each joint this far
	 * after the front ones, which makes the clickety-clack. Matches SM_CoasterCart's axles. 0 gives one click a joint.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound", meta = (ClampMin = "0", Units = "cm"))
	float WheelBase = 100.f;

	/**
	 * The wheels start to squeal in turns harder than this (see GetLateralG).
	 * The game's track has tight turns taken fast, far beyond a real coaster; at 5 g only the sharpest
	 * eighth or so of it squeals. The cart logs how much of the track squeals when the game starts.
	 */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound", meta = (ClampMin = "0"))
	float ScreechStartG = 5.f;

	/** The squeal is loudest in turns this hard or harder. */
	UPROPERTY(EditAnywhere, Category = "Rollercoaster|Sound", meta = (ClampMin = "0"))
	float ScreechFullG = 15.f;

private:
	/** Works out the ride's timing from the track. Called on every machine, so they all get the same ride. */
	void BuildTimetable();

	/** Gets how far along the track the cart is at a time into the ride. */
	float GetDistanceAtTime(float RideTime) const;

	/** Moves the cart to a distance along the track. */
	void PlaceOnTrack(float Distance);

	/** Points every local player's camera at the cart. */
	void ViewFromCart();

	/** Server time, the same on every machine. */
	double GetServerTime() const;

	/** Gets the timetable sample the cart is in: it is between this sample and the next. */
	int32 GetSampleIndex() const;

	/** Works out how hard the cart is turned sideways at a distance along the track, at a speed. In g. */
	float GetLateralGAt(float Distance, float Speed) const;

	/** True if this machine plays sounds: not on a dedicated server. */
	bool ShouldPlaySounds() const;

	/** Plays the release and starts the loops, silent until UpdateRideSounds sets their volume. */
	void StartRideSounds();

	/** Sets the loops to the cart's speed and the turn it is in, and plays clacks and clicks by distance. */
	void UpdateRideSounds(float DeltaSeconds);

	/**
	 * Fades the loops out.
	 *
	 * @param bPlayBrakes Also play the brakes: true at the end of the track, false when the ride is reset
	 */
	void StopRideSounds(bool bPlayBrakes);

	/** Starts a loop on one of the audio components. */
	void StartLoop(UAudioComponent* Audio, const TSoftObjectPtr<USoundBase>& Sound);

	/** Plays a one-shot sound to every local player, with a little random pitch so repeats don't sound identical. */
	void PlayOneShot(const TSoftObjectPtr<USoundBase>& Sound, float Volume, float PitchSpread = 0.f);

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster")
	TObjectPtr<UStaticMeshComponent> CartMesh;

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster")
	TObjectPtr<USpringArmComponent> CameraArm;

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster|Sound")
	TObjectPtr<UAudioComponent> RumbleAudio;

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster|Sound")
	TObjectPtr<UAudioComponent> WindAudio;

	UPROPERTY(VisibleAnywhere, Category = "Rollercoaster|Sound")
	TObjectPtr<UAudioComponent> ScreechAudio;

	/** When the cart starts (or started) moving, in server time. Negative before the ride starts. */
	UPROPERTY(ReplicatedUsing = OnRep_RideStartTime)
	double RideStartTime = -1.0;

	/** Starts the barker's countdown on this machine, so its "GO!" comes when the cart starts. */
	UFUNCTION()
	void OnRep_RideStartTime();

	/** Time into the ride at each sample along the track, evenly spaced by SampleSpacing. */
	TArray<float> SampleTimes;

	/** Whether the chain lift pulls the cart from the sample before to this one. Same indexing as SampleTimes. */
	TArray<bool> SampleOnLift;
	float SampleSpacing = 50.f;
	float RideDuration = 0.f;

	float CurrentDistance = 0.f;

	/** Local state, to notice when the ride starts and ends on this machine. */
	bool bWasRiding = false;
	bool bFinishedBroadcast = false;

	/** The ride sounds, loaded at BeginPlay and kept here so they aren't unloaded between plays. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> LoadedSounds;

	/** Local sound state. */
	bool bRideSoundsPlaying = false;
	bool bWasOnLift = false;
	/** Where the last clack or click played, to space them out by distance. */
	float LastSoundDistance = 0.f;

	/** Where the back wheels reach the rail joint the front wheels last clicked over. Negative when none is due. */
	float RearClickDistance = -1.f;
	float SmoothedSpeed01 = 0.f;
	float SmoothedScreech = 0.f;
};
