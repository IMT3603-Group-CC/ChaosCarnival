#include "Tiles/FallingAnvil.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr double FallSeconds = 0.7;
	constexpr double ImpactHoldSeconds = 0.18;
	constexpr double DropHeight = 320.0;
}

AFallingAnvil::AFallingAnvil()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("ImpactPoint"));
	Model = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Anvil"));
	Model->SetupAttachment(RootComponent);
	Model->SetRelativeLocation(FVector::UpVector * DropHeight);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Items/Carnival/Meshes/SM_Anvil.SM_Anvil"));
	Model->SetStaticMesh(Mesh.Object);
}

void AFallingAnvil::PostActorCreated()
{
	Super::PostActorCreated();
	if (HasAuthority()) DropStartedAt = GetWorld()->GetTimeSeconds();
}

void AFallingAnvil::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AFallingAnvil, DropStartedAt, COND_InitialOnly);
}

void AFallingAnvil::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const auto* GameState = GetWorld()->GetGameState();
	const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const double Age = Now - DropStartedAt;
	const double Progress = FMath::Clamp(Age / FallSeconds, 0.0, 1.0);
	Model->SetRelativeLocation(FVector::UpVector * (DropHeight * (1.0 - Progress * Progress)));
	if (!HasAuthority() || Age < FallSeconds) return;

	if (OnImpact.IsBound())
	{
		OnImpact.Execute();
		OnImpact.Unbind();
	}
	if (Age >= FallSeconds + ImpactHoldSeconds) Destroy();
}
