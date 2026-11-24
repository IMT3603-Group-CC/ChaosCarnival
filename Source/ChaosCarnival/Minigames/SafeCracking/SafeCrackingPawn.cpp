#include "SafeCrackingPawn.h"
#include "SafeRaceManager.h"
#include "SafeCrackingWidget.h"
#include "CrackableSafe.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/CapsuleComponent.h"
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
	bUseControllerRotationYaw = false;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetRelativeLocation(FVector(-240, 0, 130));
	Camera->SetRelativeRotation(FRotator(-15, 0, 0));
	GetCharacterMovement()->DefaultLandMovementMode = MOVE_None;
	GetCharacterMovement()->DefaultWaterMovementMode = MOVE_None;
	GetCharacterMovement()->DisableMovement();
	GetMesh()->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	StationMesh = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("StationPose"));
	StationMesh->SetupAttachment(GetMesh());
	StationMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StationMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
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
}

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
			PreviousView = PC->GetViewTarget(); PC->SetViewTargetWithBlend(Race->Safes[Slot], .65f); bCameraSafe = true;
		}
	}
}

void ASafeCrackingPawn::RestoreLocal()
{
	Direction = 0;
	if (auto* PC = Cast<APlayerController>(Controller))
	{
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

void ASafeCrackingPawn::ClientFeedback_Implementation(float Dial, ESafeProximity InProximity)
{
	ServerDial = Dial;
	Proximity = InProximity;
	if (!Race || Race->Phase < ESafeRacePhase::Active) VisualDial = Dial;
}

void ASafeCrackingPawn::ClientConfirmation_Implementation(ESafeLockResult Result, int32 Stage)
{
	switch (Result)
	{
	case ESafeLockResult::Locked: Feedback = TEXT("NUMBER LOCKED"); break;
	case ESafeLockResult::InsufficientTravel: Feedback = TEXT("TURN THE DIAL FIRST"); break;
	case ESafeLockResult::WrongDirection:
		Feedback = SafeRules::Direction(Stage) < 0 ? TEXT("TURN LEFT") : TEXT("TURN RIGHT");
		break;
	case ESafeLockResult::WrongNumber: Feedback = TEXT("WRONG NUMBER"); break;
	}
	if (Result != ESafeLockResult::Locked)
	{
		Feedback += FString::Printf(TEXT("  -%ds"), SafeRules::MissPenaltySeconds);
	}
	FeedbackUntil = GetWorld()->GetTimeSeconds() + 1.2;
	PlayCue(Result == ESafeLockResult::Locked ? 1 : 2);
}

void ASafeCrackingPawn::UpdateStationPose()
{
	if (GetNetMode() == NM_DedicatedServer || !Race || !Race->Safes.IsValidIndex(Slot) || !Race->Safes[Slot]) return;
	if (!bAlignedAtStation)
	{
		SetActorTransform(Race->GetSpawnTransform(Slot), false, nullptr, ETeleportType::TeleportPhysics);
		bAlignedAtStation = true;
	}
	USkeletalMeshComponent* Source = GetMesh();
	if (!Source->GetSkeletalMeshAsset()) return;
	if (StationMesh->GetSkinnedAsset() != Source->GetSkinnedAsset())
	{
		StationMesh->SetSkinnedAssetAndUpdate(Source->GetSkinnedAsset());
		Source->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Source->SetVisibility(false);
	}
	StationMesh->CopyPoseFromSkeletalComponent(Source);
	PoseHandAtGrip(Source, Race->Safes[Slot]->GetGripLocation());
}

void ASafeCrackingPawn::PoseHandAtGrip(USkeletalMeshComponent* Source, const FVector& Grip)
{
	const FName Upper(TEXT("upperarm_r")), Lower(TEXT("lowerarm_r")), Hand(TEXT("hand_r"));
	const FVector Shoulder = Source->GetSocketLocation(Upper);
	const FVector Elbow = Source->GetSocketLocation(Lower);
	const FVector Wrist = Source->GetSocketLocation(Hand);
	const FVector Aim = (Grip - Shoulder).GetSafeNormal();
	const double Reach = FVector::Distance(Grip, Shoulder);
	if (Reach < 1.) return;
	const double A = FVector::Distance(Elbow, Shoulder);
	const double B = FVector::Distance(Wrist, Elbow);
	const double Along = FMath::Clamp((A*A - B*B + Reach*Reach) / (2.*Reach), 0., A);
	const FVector Bend = FVector::VectorPlaneProject(GetActorRightVector() - FVector::UpVector, Aim).GetSafeNormal();
	const FVector BentElbow = Shoulder + Along*Aim + FMath::Sqrt(FMath::Max(0., A*A - Along*Along))*Bend;
	/** Rotates a source bone toward the solved limb segment and places it in world space. */
	auto PoseSegment = [&](FName Bone, FVector Original, FVector From, FVector To)
	{
		FTransform Transform = Source->GetSocketTransform(Bone);
		Transform.SetLocation(From);
		Transform.SetRotation(FQuat::FindBetweenNormals(Original.GetSafeNormal(), (To-From).GetSafeNormal()) * Transform.GetRotation());
		StationMesh->SetBoneTransformByName(Bone, Transform, EBoneSpaces::WorldSpace);
	};
	PoseSegment(Upper, Elbow-Shoulder, Shoulder, BentElbow);
	PoseSegment(Lower, Wrist-Elbow, BentElbow, Grip);
	StationMesh->SetBoneLocationByName(Hand, Grip, EBoneSpaces::WorldSpace);
	StationMesh->RefreshBoneTransforms();
}

void ASafeCrackingPawn::Tick(float Delta)
{
	Super::Tick(Delta);
	UpdateStationPose();
	if (!IsLocallyControlled()) return;
	if (!IsValid(Race))
	{
		if (bCameraSafe) RestoreLocal();
		Race = nullptr;
		for (TActorIterator<ASafeRaceManager> It(GetWorld()); It; ++It) { Race = *It; break; }
	}
	if (!IsValid(Race)) return;
	if (Race->Phase == ESafeRacePhase::CleaningUp) { RestoreLocal(); return; }
	EnsureLocalPresentation();
	const bool Active = Race->Phase == ESafeRacePhase::Active && Race->Standings.IsValidIndex(Slot) && Race->Standings[Slot].Status == ESafeStatus::Cracking;
	if (Active)
	{
		RefreshHeldInput(Delta);
		UpdatePredictedDial(Delta);
	}
	else Direction = 0;
	if (Race->Safes.IsValidIndex(Slot) && Race->Safes[Slot]) Race->Safes[Slot]->SetDial(VisualDial);
}

void ASafeCrackingPawn::EnsureLocalPresentation()
{
	if (!Screen)
	{
		auto* PC = Cast<APlayerController>(Controller);
		UClass* WidgetClass = LoadClass<USafeCrackingWidget>(nullptr, TEXT("/Game/Minigames/SafeCracking/UI/WBP_SafeCracking.WBP_SafeCracking_C"));
		Screen = CreateWidget<USafeCrackingWidget>(PC, WidgetClass ? WidgetClass : USafeCrackingWidget::StaticClass());
		if (Screen) { Screen->OwnerPawn = this; Screen->AddToPlayerScreen(90); }
	}
	if (bCracking && (!bMapped || !bCameraSafe)) OnRep_Cracking();
}

void ASafeCrackingPawn::RefreshHeldInput(float Delta)
{
	SendElapsed += Delta;
	if (SendElapsed >= .1f) { SendElapsed = 0; ServerRotate(Race->Session, ++Sequence, Direction); }
}

void ASafeCrackingPawn::UpdatePredictedDial(float Delta)
{
	VisualDial = SafeRules::Wrap(VisualDial + Direction * SafeRules::Speed * Delta);
	const float Error = FMath::Fmod(ServerDial - VisualDial + 150.f, 100.f) - 50.f;
	VisualDial = SafeRules::Wrap(VisualDial + Error * FMath::Min(1.f, Delta * 10.f));
	const int32 Number = FMath::RoundToInt(VisualDial) % 100;
	if (Number != LastTickNumber)
	{
		LastTickNumber = Number;
		float Volume = .25f;
		if (Proximity == ESafeProximity::Near) Volume = .6f;
		if (Proximity == ESafeProximity::InRange) Volume = 1.f;
		PlayCue(0, Volume);
	}
}

void ASafeCrackingPawn::EndPlay(const EEndPlayReason::Type Reason) { RestoreLocal(); Super::EndPlay(Reason); }
void ASafeCrackingPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASafeCrackingPawn, Race); DOREPLIFETIME(ASafeCrackingPawn, Slot); DOREPLIFETIME(ASafeCrackingPawn, bCracking);
}
