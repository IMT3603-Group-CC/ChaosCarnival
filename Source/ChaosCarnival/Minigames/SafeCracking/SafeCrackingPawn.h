#pragma once

#include "CoreMinimal.h"
#include "SafeRaceTypes.h"
#include "GameFramework/Character.h"
#include "SafeCrackingPawn.generated.h"

class ASafeRaceManager;
class USafeCrackingWidget;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
class USoundBase;
struct FInputActionValue;

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API ASafeCrackingPawn : public ACharacter
{
	GENERATED_BODY()
public:
	/** Creates a stationary character with a poseable mesh and loads the station input and audio assets. */
	ASafeCrackingPawn();
	/** Updates the station pose. The owning player also predicts dial motion and refreshes held input on the server. */
	virtual void Tick(float Delta) override;
	/** Binds rotation changes, including releases and cancellations, and submits one confirmation per press. */
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	/** Releases the local input mapping, camera override and HUD when the pawn leaves play. */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Replicates the pawn's race, station assignment and cracking state. */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) TObjectPtr<ASafeRaceManager> Race;
	UPROPERTY(Replicated) int32 Slot = INDEX_NONE;
	UPROPERTY(ReplicatedUsing=OnRep_Cracking) bool bCracking = false;
	/** The server changes the session lock and applies it immediately for a locally controlled host. */
	void SetCracking(bool Value);
	/** Keeps pause blocked while the pawn is cracking or its race is showing the countdown, gameplay or results. */
	bool BlocksPause() const;
	float VisualDial = 0;
	ESafeProximity Proximity = ESafeProximity::Far;
	FString Feedback;
	double FeedbackUntil = 0;
	/** Supplies the owning client with the server dial reading and proximity band for prediction and cues. */
	UFUNCTION(Client, Unreliable) void ClientFeedback(float Dial, ESafeProximity InProximity);
	/** Assigns the station and seeds both predicted and authoritative dial readings on the owning client. */
	UFUNCTION(Client, Reliable) void ClientInitializeSession(ASafeRaceManager* InRace, int32 InSlot, float Dial);
	/** Displays the authoritative result and plays its cue. Stage identifies the attempted lock for direction hints. */
	UFUNCTION(Client, Reliable) void ClientConfirmation(ESafeLockResult Result, int32 Stage);
private:
	/** Solves the right arm from the copied character pose to a world-space grip. */
	void PoseHandAtGrip(USkeletalMeshComponent* Source, const FVector& Grip);
	/** Creates the local HUD and retries camera and input setup as replicated references arrive. */
	void EnsureLocalPresentation();
	/** Periodically resends the current direction while the local competitor is active. */
	void RefreshHeldInput(float Delta);
	/** Predicts the visible reading, corrects toward server feedback and plays clicks on crossed numbers. */
	void UpdatePredictedDial(float Delta);
	friend class FSafePIEScenario;
	/** Applies station input and camera overrides for the local player, or restores them when cracking ends. */
	UFUNCTION() void OnRep_Cracking();
	/** Submits a reliable lock attempt with the held direction and serial from the originating session. */
	UFUNCTION(Server, Reliable) void ServerConfirm(int32 Session, uint32 Serial, int8 Dir);
	/** Reports held direction to the server. Later updates can supersede a dropped rotation packet. */
	UFUNCTION(Server, Unreliable) void ServerRotate(int32 Session, uint32 Serial, int8 Dir);
	/** Combines keyboard aliases into a signed direction and sends changes during active play. */
	void Rotate(const FInputActionValue& Value);
	/** Submits a sequenced lock attempt while the pawn is cracking in an active race. */
	void Confirm();
	/** Aligns the pawn with its station and bends the right arm toward the moving dial grip. */
	void UpdateStationPose();
	bool bAlignedAtStation = false;
	UPROPERTY() TObjectPtr<class UPoseableMeshComponent> StationMesh;
	/** Clears held rotation, removes station controls and HUD, and restores the previous view when available. */
	void RestoreLocal();
	/** Plays an available indexed sound in 2D at the supplied volume. */
	void PlayCue(int32 Index, float Volume = 1.f);
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY() TObjectPtr<UInputAction> RotateAction;
	UPROPERTY() TObjectPtr<UInputAction> ConfirmAction;
	UPROPERTY() TObjectPtr<USafeCrackingWidget> Screen;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Sounds;
	uint32 Sequence = 0;
	int8 Direction = 0;
	float ServerDial = 0;
	float SendElapsed = 0;
	int32 LastTickNumber = -1;
	bool bMapped = false;
	bool bCameraSafe = false;
	TWeakObjectPtr<AActor> PreviousView;
};
