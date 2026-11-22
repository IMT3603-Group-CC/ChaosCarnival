#include "SafeCrackingPawn.h"
#include "SafeRaceManager.h"
#include "SafeCrackingWidget.h"
#include "CrackableSafe.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"

ASafeCrackingPawn::ASafeCrackingPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetRelativeLocation(FVector(-240, 0, 130));
	Camera->SetRelativeRotation(FRotator(-15, 0, 0));
	GetCharacterMovement()->MaxWalkSpeed = 260;
	Mapping = LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/Minigames/SafeCracking/Input/IMC_SafeCracking.IMC_SafeCracking"));
	RotateAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Minigames/SafeCracking/Input/IA_SafeRotate.IA_SafeRotate"));
	ConfirmAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Minigames/SafeCracking/Input/IA_SafeConfirm.IA_SafeConfirm"));
	for (const TCHAR* Name : {TEXT("Tick"), TEXT("Lock"), TEXT("Error"), TEXT("Unlock")})
	{
		const FString Path = FString::Printf(TEXT("/Game/Minigames/SafeCracking/Audio/S_Safe%s.S_Safe%s"), Name, Name);
		Sounds.Add(LoadObject<USoundBase>(nullptr, *Path));
	}
}

void ASafeCrackingPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	if (auto* EI = Cast<UEnhancedInputComponent>(Input))
	{
		if (RotateAction)
		{
			EI->BindAction(RotateAction, ETriggerEvent::Triggered, this, &ASafeCrackingPawn::Rotate);
			EI->BindAction(RotateAction, ETriggerEvent::Completed, this, &ASafeCrackingPawn::Rotate);
			EI->BindAction(RotateAction, ETriggerEvent::Canceled, this, &ASafeCrackingPawn::Rotate);
		}
		if (ConfirmAction) EI->BindAction(ConfirmAction, ETriggerEvent::Started, this, &ASafeCrackingPawn::Confirm);
	}
	Input->BindKey(EKeys::E, IE_Pressed, this, &ASafeCrackingPawn::Ready);
}

void ASafeCrackingPawn::MoveForward(float Value) { if (!bCracking) AddMovementInput(FVector::ForwardVector, Value); }
void ASafeCrackingPawn::MoveRight(float Value) { if (!bCracking) AddMovementInput(FVector::RightVector, Value); }
void ASafeCrackingPawn::Ready() { if (Race && Race->Phase == ESafeRacePhase::Preparing) ServerReady(); }
void ASafeCrackingPawn::ServerReady_Implementation() { if (Race) Race->Ready(this); }
void ASafeCrackingPawn::ServerRotate_Implementation(int32 Session, uint32 Serial, int8 Dir) { if (Race) Race->Input(this, Session, Serial, Dir, false); }
void ASafeCrackingPawn::ServerConfirm_Implementation(int32 Session, uint32 Serial, int8 Dir) { if (Race) Race->Input(this, Session, Serial, Dir, true); }

void ASafeCrackingPawn::Rotate(const FInputActionValue& Value)
{
	// X counts left aliases and Y counts right aliases. Normalize each side before
	// subtracting, so A + Left + D cancels just like A + D.
	const FVector2D Sides = Value.Get<FVector2D>();
	const int8 Next = int8(Sides.Y > .5f) - int8(Sides.X > .5f);
	if (Next != Direction && IsValid(Race) && Race->Phase == ESafeRacePhase::Active)
	{ Direction = Next; ServerRotate(Race->Session, ++Sequence, Direction); SendElapsed = 0; }
}

void ASafeCrackingPawn::Confirm()
{
	if (Race && Race->Phase == ESafeRacePhase::Active && bCracking) ServerConfirm(Race->Session, ++Sequence, Direction);
}

bool ASafeCrackingPawn::BlocksPause() const { return bCracking || (IsValid(Race) && Race->IsLocked()); }

void ASafeCrackingPawn::SetCracking(bool Value)
{
	if (!HasAuthority()) return;
	bCracking = Value;
	if (Value) { GetCharacterMovement()->StopMovementImmediately(); GetCharacterMovement()->DisableMovement(); }
	else GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	OnRep_Cracking(); ForceNetUpdate();
}

void ASafeCrackingPawn::OnRep_Cracking()
{
	if (!IsLocallyControlled()) return;
	if (!bCracking) { RestoreLocal(); return; }
	if (auto* PC = Cast<APlayerController>(Controller))
	{
		if (!bMapped && PC->GetLocalPlayer() && Mapping)
		{
			if (auto* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{ Sub->AddMappingContext(Mapping, 100); bMapped = true; }
		}
		if (!bCameraSafe && Race && Race->Safes.IsValidIndex(Slot) && Race->Safes[Slot])
		{
			// OwnerNoSee follows the view target, which is now the safe rather than the pawn.
			bPreviouslyHiddenByController = PC->HiddenActors.Contains(this);
			PC->HiddenActors.AddUnique(this);
			PreviousView = PC->GetViewTarget(); PC->SetViewTargetWithBlend(Race->Safes[Slot], .65f); bCameraSafe = true;
		}
	}
}

void ASafeCrackingPawn::RestoreLocal()
{
	Direction = 0;
	if (auto* PC = Cast<APlayerController>(Controller))
	{
		if (bCameraSafe && !bPreviouslyHiddenByController) PC->HiddenActors.Remove(this);
		if (bMapped && PC->GetLocalPlayer())
			if (auto* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer())) Sub->RemoveMappingContext(Mapping);
		if (bCameraSafe) PC->SetViewTargetWithBlend(PreviousView.IsValid() ? PreviousView.Get() : this, .5f);
	}
	bMapped = false; bCameraSafe = false;
	if (Screen) { Screen->RemoveFromParent(); Screen = nullptr; }
}

void ASafeCrackingPawn::PlayCue(int32 Index, float Volume)
{
	if (Sounds.IsValidIndex(Index) && Sounds[Index]) UGameplayStatics::PlaySound2D(this, Sounds[Index], Volume);
}

void ASafeCrackingPawn::ClientInitializeSession_Implementation(ASafeRaceManager* InRace, int32 InSlot, float Dial)
{
	Race = InRace; Slot = InSlot; ServerDial = Dial; VisualDial = Dial;
}

void ASafeCrackingPawn::ClientFeedback_Implementation(float Dial, bool Near)
{
	ServerDial = Dial; bNearTarget = Near;
	if (!Race || Race->Phase < ESafeRacePhase::Active) VisualDial = Dial;
}

void ASafeCrackingPawn::ClientConfirmation_Implementation(bool Correct)
{
	Feedback = Correct ? TEXT("NUMBER LOCKED") : TEXT("WRONG NUMBER  -3s");
	FeedbackUntil = GetWorld()->GetTimeSeconds() + 1.2;
	PlayCue(Correct ? 1 : 2);
}

void ASafeCrackingPawn::Tick(float Delta)
{
	Super::Tick(Delta);
	if (!IsLocallyControlled()) return;
	if (!bCracking)
	{
		if (auto* PC = Cast<APlayerController>(Controller))
		{
			MoveForward(float(PC->IsInputKeyDown(EKeys::W)) - float(PC->IsInputKeyDown(EKeys::S)));
			MoveRight(float(PC->IsInputKeyDown(EKeys::D)) - float(PC->IsInputKeyDown(EKeys::A)));
		}
	}
	if (!IsValid(Race))
	{
		if (bCameraSafe) RestoreLocal();
		Race = nullptr;
		for (TActorIterator<ASafeRaceManager> It(GetWorld()); It; ++It) { Race = *It; break; }
	}
	if (!IsValid(Race)) return;
	if (Race->Phase == ESafeRacePhase::CleaningUp) { RestoreLocal(); return; }
	if (!Screen)
	{
		auto* PC = Cast<APlayerController>(Controller);
		UClass* WidgetClass = LoadClass<USafeCrackingWidget>(nullptr, TEXT("/Game/Minigames/SafeCracking/UI/WBP_SafeCracking.WBP_SafeCracking_C"));
		Screen = CreateWidget<USafeCrackingWidget>(PC, WidgetClass ? WidgetClass : USafeCrackingWidget::StaticClass());
		if (Screen) { Screen->OwnerPawn = this; Screen->AddToPlayerScreen(90); }
	}
	if (bCracking && (!bMapped || !bCameraSafe)) OnRep_Cracking();
	const bool Active = Race->Phase == ESafeRacePhase::Active && Race->Standings.IsValidIndex(Slot) && Race->Standings[Slot].Status == ESafeStatus::Cracking;
	if (Active)
	{
		SendElapsed += Delta;
		if (SendElapsed >= .1f) { SendElapsed = 0; ServerRotate(Race->Session, ++Sequence, Direction); }
		VisualDial = SafeRules::Wrap(VisualDial + Direction * SafeRules::Speed * Delta);
		const float Error = FMath::Fmod(ServerDial - VisualDial + 150.f, 100.f) - 50.f;
		VisualDial = SafeRules::Wrap(VisualDial + Error * FMath::Min(1.f, Delta * 10.f));
		const int32 Number = FMath::RoundToInt(VisualDial) % 100;
		if (Number != LastTickNumber) { LastTickNumber = Number; PlayCue(0, bNearTarget ? 1.f : .25f); }
	}
	else Direction = 0;
	if (Race->Safes.IsValidIndex(Slot) && Race->Safes[Slot]) Race->Safes[Slot]->SetDial(VisualDial);
}

void ASafeCrackingPawn::EndPlay(const EEndPlayReason::Type Reason) { RestoreLocal(); Super::EndPlay(Reason); }
void ASafeCrackingPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASafeCrackingPawn, Race); DOREPLIFETIME(ASafeCrackingPawn, Slot); DOREPLIFETIME(ASafeCrackingPawn, bCracking);
}
