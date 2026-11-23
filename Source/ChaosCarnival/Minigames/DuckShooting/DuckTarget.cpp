#include "DuckTarget.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The box shots hit, around the whole duck from the bottom of its body to the top of its hat.
	const FVector HitBoxCenter(-4.f, 0.f, 42.f);
	const FVector HitBoxExtent(52.f, 46.f, 76.f);
}

ADuckTarget::ADuckTarget()
{
	PrimaryActorTick.bCanEverTick = true;

	// Only whether the duck is down is sent. Every machine moves the duck itself.
	bReplicates = true;

	// Makes sure every player gets the duck going down.
	bAlwaysRelevant = true;

	Root =CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Duck = CreateDefaultSubobject<USceneComponent>(TEXT("Duck"));
	Duck->SetupAttachment(Root);

	// The model is only what the duck looks like. The hit box is what shots hit.
	Model = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Model"));
	Model->SetupAttachment(Duck);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PurpleHatDuck(
		TEXT("/Game/Minigames/DuckShooting/SM_DuckPurpleHat.SM_DuckPurpleHat")
	);
	if (PurpleHatDuck.Succeeded())
	{
		Model->SetStaticMesh(PurpleHatDuck.Object);
	}

	// Shots are traced on the Visibility channel, so that is all the box blocks.
	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Duck);
	HitBox->SetRelativeLocation(HitBoxCenter);
	HitBox->InitBoxExtent(HitBoxExtent);
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCanEverAffectNavigation(false);

	// The default hit sound. Pick another in the Details panel.
	HitSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Minigames/DuckShooting/Sounds/TargetHitSoundEffect.TargetHitSoundEffect")));
}

/**
 * Shows the duck as down if it already is when a player's machine starts it.
 */
void ADuckTarget::BeginPlay()
{
	Super::BeginPlay();

	// No sound, since nobody just shot it.
	UpdateKnockedDownLook();
}

/**
 * Moves the duck along its path. The path goes from one end to the other and back, using the server's clock.
 */
void ADuckTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (TravelDistance <= 0.f)
	{
		return;
	}

	// How far through one trip there and back the duck is, from 0 to 1.
	const double TripLength = 2.0 * TravelDistance;
	const double Trip = FMath::Frac(GetServerTime() * Speed / TripLength + StartOffset);

	// 0 to 1 on the way there, 1 to 0 on the way back.
	const float Alpha = static_cast<float>(Trip < 0.5 ? Trip * 2.0 : 2.0 - Trip * 2.0);

	const float Offset = FMath::Lerp(-TravelDistance / 2.f, TravelDistance / 2.f, Alpha);
	Duck->SetRelativeLocation(FVector(0.f, Offset, 0.f));
}

/**
 * Knocks the duck down and stands it back up after RespawnDelay.
 * @return True if the duck was knocked down
 */
bool ADuckTarget::TryKnockDown()
{
	if (!HasAuthority() || bKnockedDown)
	{
		return false;
	}

	bKnockedDown = true;

	// OnRep only runs on clients, so the server (the host's screen) updates itself.
	OnRep_KnockedDown();

	GetWorldTimerManager().SetTimer(StandUpTimer, this, &ADuckTarget::StandUp, RespawnDelay, false);
	return true;
}

/**
 * Stands the duck back up so it can be shot again.
 */
void ADuckTarget::StandUp()
{
	bKnockedDown = false;
	OnRep_KnockedDown();
}

/**
 * Shows that the duck went down or stood up. Runs on every player's machine, so everyone hears the hit.
 */
void ADuckTarget::OnRep_KnockedDown()
{
	UpdateKnockedDownLook();

	if (!bKnockedDown)
	{
		return;
	}

	if (USoundBase* Sound = HitSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Duck->GetComponentLocation());
	}
}

/**
 * Hides the duck while it is down, and turns off its hit box so shots go through it.
 */
void ADuckTarget::UpdateKnockedDownLook()
{
	Duck->SetVisibility(!bKnockedDown, true);
	HitBox->SetCollisionEnabled(bKnockedDown ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
}

/**
 * @return The server's game time, which every machine knows
 */
double ADuckTarget::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	if (GameState)
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World ? World->GetTimeSeconds() : 0.0;
}

void ADuckTarget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(StandUpTimer);
	Super::EndPlay(EndPlayReason);
}

void ADuckTarget::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADuckTarget, bKnockedDown);
}
