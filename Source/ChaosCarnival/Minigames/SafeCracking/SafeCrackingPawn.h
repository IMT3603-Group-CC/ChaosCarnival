#pragma once

#include "CoreMinimal.h"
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
	ASafeCrackingPawn();
	virtual void Tick(float Delta) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) TObjectPtr<ASafeRaceManager> Race;
	UPROPERTY(Replicated) int32 Slot = INDEX_NONE;
	UPROPERTY(ReplicatedUsing=OnRep_Cracking) bool bCracking = false;
	void SetCracking(bool Value);
	bool BlocksPause() const;
	float VisualDial = 0;
	bool bNearTarget = false;
	FString Feedback;
	double FeedbackUntil = 0;
	UFUNCTION(Client, Unreliable) void ClientFeedback(float Dial, bool Near);
	UFUNCTION(Client, Reliable) void ClientInitializeSession(ASafeRaceManager* InRace, int32 InSlot, float Dial);
	UFUNCTION(Client, Reliable) void ClientConfirmation(bool Correct);
private:
	friend class FSafePIEScenario;
	UFUNCTION() void OnRep_Cracking();
	UFUNCTION(Server, Reliable) void ServerReady();
	UFUNCTION(Server, Reliable) void ServerConfirm(int32 Session, uint32 Serial, int8 Dir);
	UFUNCTION(Server, Unreliable) void ServerRotate(int32 Session, uint32 Serial, int8 Dir);
	void Rotate(const FInputActionValue& Value);
	void Confirm();
	void Ready();
	void MoveForward(float Value);
	void MoveRight(float Value);
	void RestoreLocal();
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
	bool bPreviouslyHiddenByController = false;
	TWeakObjectPtr<AActor> PreviousView;
};
