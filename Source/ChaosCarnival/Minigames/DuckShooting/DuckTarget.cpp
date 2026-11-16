#include "DuckTarget.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ADuckTarget::ADuckTarget()
{
	PrimaryActorTick.bCanEverTick = true;

	// Only whether the duck is down is sent. Every machine moves the duck itself.
	bReplicates = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetRelativeScale3D(FVector(0.5f));

	// A cube until the duck gets a real mesh, so it can be seen and shot straight away.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Mesh->SetStaticMesh(Cube.Object);
	}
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
	Mesh->SetRelativeLocation(FVector(0.f, Offset, 0.f));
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
 * Hides the duck while it is down, and turns off its collision so shots go through it.
 */
void ADuckTarget::OnRep_KnockedDown()
{
	Mesh->SetVisibility(!bKnockedDown);
	Mesh->SetCollisionEnabled(bKnockedDown ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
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
