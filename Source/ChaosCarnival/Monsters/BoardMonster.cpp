#include "Monsters/BoardMonster.h"
#include "Monsters/BoardMonsterManager.h"
#include "Monsters/MonsterSpawnCamera.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "TurnSystem/BoardPathTypes.h"
#include "TurnSystem/TurnManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Tiles/TileManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Shakes/PerlinNoiseCameraShakePattern.h"
#include "TimerManager.h"

UMonsterImpactShake::UMonsterImpactShake(const FObjectInitializer& Init) : Super(Init)
{
	auto* Shake = CreateDefaultSubobject<UPerlinNoiseCameraShakePattern>(TEXT("Impact"));
	Shake->Duration = 0.32f;
	Shake->BlendInTime = 0.025f;
	Shake->BlendOutTime = 0.22f;
	Shake->LocationAmplitudeMultiplier = 7.f;
	Shake->RotationAmplitudeMultiplier = 1.8f;
	Shake->LocationFrequencyMultiplier = 16.f;
	Shake->RotationFrequencyMultiplier = 14.f;
	SetRootShakePattern(Shake);
}

ABoardMonster::ABoardMonster()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("BoardPosition")));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Creature"));
	Body->SetupAttachment(RootComponent);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetRelativeScale3D(FVector(0.48));
	Body->SetRelativeRotation(FRotator(0, 90, 0));
	Aura = CreateDefaultSubobject<UPointLightComponent>(TEXT("BoardGlow"));
	Aura->SetupAttachment(RootComponent);
	Aura->SetRelativeLocation(FVector(0, 0, 85));
	Aura->SetAttenuationRadius(280);
	Aura->SetCastShadows(false);
	Movement = CreateDefaultSubobject<UBoardPawnMovementComponent>(TEXT("BoardTravel"));
	Footstep = LoadObject<USoundBase>(nullptr, TEXT("/Game/Minigames/HighStriker/Sounds/S_HighStriker_Hit"));
	Impact = Footstep;
}

void ABoardMonster::ConfigureArt(const TCHAR* Folder, const TCHAR* Name, const TCHAR* Travel, const TCHAR* Attack, const TCHAR* Stance)
{
	const FString Path = FString::Printf(TEXT("/Game/Characters/%s/SkeletalMeshes/%s"), Folder, Name);
	Body->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr, *Path));
	Locomotion = LoadObject<UAnimSequence>(nullptr, *(Path + TEXT("_Anim")));
	if (Travel) TravelAnimation = LoadObject<UAnimSequence>(nullptr, *(Path + Travel));
	if (Attack) AttackAnimation = LoadObject<UAnimSequence>(nullptr, *(Path + Attack));
	if (Stance) StanceAnimation = LoadObject<UAnimSequence>(nullptr, *(Path + Stance));
	// A travel update can arrive during a bite or headbutt. The replicated monster state owns mesh playback.
	Movement->IdleAnimation = nullptr;
	Movement->MovingAnimation = nullptr;
}

void ABoardMonster::BeginPlay()
{
	Super::BeginPlay();
	BaseScale = Body->GetRelativeScale3D();
	MeshYaw = Body->GetRelativeRotation().Yaw;
	OnRep_State();
}

void ABoardMonster::Initialize(ABoardMonsterManager& Board, AActor* SpawnTile, int32 Player)
{
	Manager = &Board;
	CurrentTile = SpawnTile;
	TargetIndex = Player;
	SetState(EMonsterState::Spawning);
}

void ABoardMonster::SetState(EMonsterState Next)
{
	if (State == Next)
		return;
	State = Next;
	OnRep_State();
	ForceNetUpdate();
}

void ABoardMonster::UpdateStatus()
{
	if (auto* Board = Cast<ABoardMonsterManager>(GetOwner()))
		Board->RefreshStatus();
}

FText ABoardMonster::Status() const
{
	return MonsterName;
}

FText ABoardMonster::GetTargetLabel() const
{
	if (Manager && Manager->Turns)
		return Manager->Turns->GetPlayerLabel(TargetIndex);

	// Clients have the replicated player states, while the host owns the board controllers.
	if (const auto* GameState = GetWorld()->GetGameState())
	{
		for (const auto& PlayerState : GameState->PlayerArray)
		{
			const auto* Player = Cast<AChaosCarnivalPlayerState>(PlayerState.Get());
			if (Player && Player->BoardPlayerIndex == TargetIndex && !Player->GetPlayerName().IsEmpty())
				return FText::FromString(Player->GetPlayerName());
		}
	}
	return NSLOCTEXT("Monsters", "UnnamedTarget", "a player");
}

void ABoardMonster::OnRep_State()
{
	UpdateStatus();
	if (BaseScale.IsNearlyZero() || GetNetMode() == NM_DedicatedServer)
		return;
	PoseTime = 0;
	Body->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0, MeshYaw, 0));
	if (State == EMonsterState::Searching)
		Body->SetRelativeLocation(FVector(-48, 0, 0));
	Body->SetRelativeScale3D(BaseScale);
	PlayStateAnimation();
	SetActorTickEnabled(State != EMonsterState::Inactive && (State != EMonsterState::Searching || HurtTime > 0));
}

void ABoardMonster::PlayStateAnimation()
{
	UAnimSequence* Clip = nullptr;
	bool bLoop = true;
	switch (State)
	{
	case EMonsterState::Pursuing:
	case EMonsterState::Accelerating:
	case EMonsterState::Charging:
		Clip = TravelAnimation;
		break;
	case EMonsterState::Attacking:
	case EMonsterState::Headbutting:
	case EMonsterState::LaunchingPlayer:
		Clip = AttackAnimation;
		bLoop = false;
		break;
	case EMonsterState::LiningUp:
	case EMonsterState::Blocking:
		Clip = StanceAnimation;
		break;
	case EMonsterState::Defeated:
	case EMonsterState::Despawning:
		Clip = DeathAnimation;
		bLoop = false;
		break;
	default:
		break;
	}
	if (!Clip)
	{
		Clip = Locomotion;
		bLoop = true;
	}
	if (!Clip || !Body->GetSkeletalMeshAsset() || Clip->GetSkeleton() != Body->GetSkeletalMeshAsset()->GetSkeleton())
		return;
	auto* Player = Body->GetSingleNodeInstance();
	if (!Player || Player->GetCurrentAsset() != Clip || Player->IsLooping() != bLoop)
		Body->PlayAnimation(Clip, bLoop);
	Body->SetPlayRate(State == EMonsterState::Charging ? 1.5f : 1.f);
}

void ABoardMonster::Tick(float Delta)
{
	Super::Tick(Delta);
	PoseTime += Delta;
	if (HurtTime > 0)
	{
		HurtTime = FMath::Max(0.f, HurtTime - Delta);
		if (HurtTime == 0 && HurtAnimation) PlayStateAnimation();
	}
	const float Stride = FMath::Abs(FMath::Sin(PoseTime * (State == EMonsterState::Charging ? 21.f : 11.f)));
	FVector Offset(0, 0, 0);
	float Pitch = 0, Scale = 1;
	switch (State)
	{
	case EMonsterState::SelectingTile:
	case EMonsterState::Spawning:
		Scale = FMath::Clamp(PoseTime / 0.45f, 0.05f, 1.f);
		break;
	case EMonsterState::Pursuing:
	case EMonsterState::Accelerating:
	case EMonsterState::Charging:
		Offset.Z = Stride * 8;
		Pitch = State == EMonsterState::Charging ? -15.f : -4.f;
		break;
	case EMonsterState::Searching:
		Offset.X = -48;
		break;
	case EMonsterState::Headbutting:
	case EMonsterState::Attacking:
		Offset.X = -48 + 48 * FMath::Sin(PI * FMath::Clamp(PoseTime / .42f, 0.f, 1.f));
		Pitch = -(Offset.X + 48) * .52f;
		break;
	case EMonsterState::Moving:
		Offset.Z = 65 * (1 - FMath::Clamp(PoseTime / .38f, 0.f, 1.f));
		break;
	case EMonsterState::Blocking:
		Scale = 1.04f + .035f * FMath::Sin(PoseTime * 3);
		break;
	case EMonsterState::Defeated:
	case EMonsterState::Despawning:
		Scale = FMath::Clamp(1 - PoseTime / .48f, 0.01f, 1.f);
		Pitch = -78 * (1 - Scale);
		break;
	default:
		break;
	}
	Body->SetRelativeLocationAndRotation(Offset, FRotator(Pitch + HurtTime * 85, MeshYaw, 0));
	Body->SetRelativeScale3D(BaseScale * Scale);
	Aura->SetIntensity((State == EMonsterState::Blocking ? 3000 + 800 * FMath::Sin(PoseTime * 2.f) : 1400) +
	                   HurtTime * 12500);
	if (State == EMonsterState::Searching && HurtTime <= 0)
		SetActorTickEnabled(false);
}

void ABoardMonster::MulticastCue_Implementation(bool Hit, bool Hurt, float Pitch)
{
	if (GetNetMode() == NM_DedicatedServer)
		return;
	if (Hit)
	{
		if (Hurt)
		{
			if (HurtAnimation) Movement->PlayOneShot(HurtAnimation);
			HurtTime = .32f;
			SetActorTickEnabled(true);
		}
		else if (State == EMonsterState::Blocking && AttackAnimation)
		{
			Movement->PlayOneShot(AttackAnimation);
		}
	}
	if (USoundBase* Sound = Hit ? Impact : Footstep)
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), Hit ? 1.f : .38f, Pitch);
}

void ABoardMonster::MulticastShowSpawnCamera_Implementation(double ServerEndTime)
{
	UWorld* World = GetWorld();
	if (GetNetMode() == NM_DedicatedServer)
		return;
	// Subtract time spent in transit so a late reveal still ends when the server starts the action.
	const auto* GameState = World->GetGameState();
	const double Remaining = ServerEndTime - (GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds());
	if (Remaining <= 0)
		return;
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager)
			continue;
		auto* Camera = PC->PlayerCameraManager.Get();
		const auto Class = UMonsterSpawnCamera::StaticClass();
		auto* Modifier = Camera->FindCameraModifierByClass(Class);
		if (!Modifier)
			Modifier = Camera->AddNewCameraModifier(Class);
		if (auto* Shot = Cast<UMonsterSpawnCamera>(Modifier))
			Shot->Show(*this, World->GetTimeSeconds() + Remaining);
	}
}

void ABoardMonster::Wait(float Seconds)
{
	if (State == EMonsterState::Spawning || State == EMonsterState::SelectingTile)
		Seconds = FMath::Max(Seconds, Manager->SpawnCameraSeconds);
	GetWorldTimerManager().SetTimer(Timer, this, &ABoardMonster::Think, FMath::Max(.02f, Seconds), false);
}

void ABoardMonster::MoveTo(AActor* Next, float Seconds, float InitialSpeedRatio)
{
	Destination = Next;
	if (Manager->TileManager && Manager->TileManager->IsPortalEntrance(CurrentTile))
	{
		const auto& P = Manager->TileManager->Portal;
		Seconds = UBoardPawnMovementComponent::PortalDuration;
		Movement->StartPortalTravel(P.EntranceGate->GetActorLocation(), P.ExitGate->GetActorLocation(),
		                            Next->GetActorLocation());
	}
	else
		Movement->StartTravel(Next->GetActorLocation(), Seconds, InitialSpeedRatio);
	MulticastCue(false, false, State == EMonsterState::Charging ? 1.2f : .6f);
	GetWorldTimerManager().SetTimer(Timer, this, &ABoardMonster::Arrive, FMath::Max(.05f, Seconds), false);
}

void ABoardMonster::Arrive()
{
	if (!IsValid(CurrentTile) || !IsValid(Manager))
	{
		Withdraw();
		return;
	}
	AActor* Next = Destination.Get();
	Destination.Reset();
	auto* Target = Manager->Turns->GetBoardPlayerState(TargetIndex);
	// A tile can become blocked or occupied mid-step. Only the intended target may share the destination.
	if (FBoardTileLinks::IsWalkable(Next) && (!Manager->Occupied(Next) || (Target && Target->CurrentTile == Next)))
	{
		Movement->StopTravel(true);
		CurrentTile = Next;
	}
	else
	{
		SetActorLocation(CurrentTile->GetActorLocation());
		Movement->StopTravel(false);
	}
	ForceNetUpdate();
	Think();
}

void ABoardMonster::Interrupt()
{
	GetWorldTimerManager().ClearTimer(Timer);
	if (Destination.IsValid() && IsValid(CurrentTile))
	{
		SetActorLocation(CurrentTile->GetActorLocation());
		Movement->StopTravel(false);
	}
	Destination.Reset();
	SetState(EMonsterState::Searching);
}

void ABoardMonster::Withdraw()
{
	GetWorldTimerManager().ClearTimer(Timer);
	if (State == EMonsterState::Defeated)
		SetActorHiddenInGame(true);
	SetState(EMonsterState::Despawning);
	SetLifeSpan(.48f);
	if (IsValid(Manager))
		Manager->Retire(*this);
}

void ABoardMonster::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(Timer);
	Super::EndPlay(Reason);
}

void ABoardMonster::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABoardMonster, CurrentTile);
	DOREPLIFETIME(ABoardMonster, TargetIndex);
	DOREPLIFETIME(ABoardMonster, State);
}
