#include "Movement/BoardPawnMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

void UBoardPawnMovementComponent::StartPortalTravel(FVector EntranceGate, FVector ExitGate, const FVector& Destination)
{
	if (!GetOwner()->HasAuthority()) return;
	Travel.Start = GetOwner()->GetActorLocation();
	Travel.Destination = Destination;
	// Both paths run through the openings at the board pawn's standing height.
	EntranceGate.Z = Travel.Start.Z;
	ExitGate.Z = Destination.Z;
	Travel.EntranceGate = EntranceGate;
	Travel.ExitGate = ExitGate;
	Travel.StartTime = GetServerTime();
	Travel.Duration = PortalDuration;
	Travel.bPortal = true;
	OnRep_Travel();
	GetOwner()->ForceNetUpdate();
}

UStaticMeshComponent* UBoardPawnMovementComponent::CreateGateSurface(FVector Gate, FVector TowardTile, bool bExit)
{
	auto* Surface = NewObject<UStaticMeshComponent>(GetOwner());
	Surface->SetMobility(EComponentMobility::Movable);
	Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Surface->SetGenerateOverlapEvents(false);
	Surface->SetCanEverAffectNavigation(false);
	Surface->SetCastShadow(false);
	Surface->SetStaticMesh(PortalPlane);
	Surface->SetMaterial(0, PortalMaterial);
	const FVector Normal = TowardTile.GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Normal);
	Surface->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXZ(Right, Normal).ToQuat(),
		Gate + Normal * 62.f + FVector(0, 0, 38.f), FVector(2.2, 2.85, 1.0)));
	Surface->RegisterComponent();
	if (auto* Material = Surface->CreateDynamicMaterialInstance(0))
	{
		Material->SetScalarParameterValue(TEXT("ExitGate"), bExit ? 1.f : 0.f);
	}
	return Surface;
}

void UBoardPawnMovementComponent::BeginPortalVisuals()
{
	bPortalVisualsActive = true;
	bSampledExit = false;
	if (Mesh) PortalMeshScale = Mesh->GetRelativeScale3D();
	if (GetNetMode() != NM_DedicatedServer && PortalPlane && PortalMaterial)
	{
		GateSurfaces.Add(CreateGateSurface(Travel.EntranceGate, Travel.Start - Travel.EntranceGate, false));
		GateSurfaces.Add(CreateGateSurface(Travel.ExitGate, Travel.Destination - Travel.ExitGate, true));
	}
}

void UBoardPawnMovementComponent::SamplePortal(float Alpha)
{
	const bool bExit = Alpha >= 0.5f;
	const float Leg = bExit ? 2.f * Alpha - 1.f : 2.f * Alpha;
	const FVector From = bExit ? Travel.ExitGate : Travel.Start;
	const FVector To = bExit ? Travel.Destination : Travel.EntranceGate;
	const float Ease = FMath::SmoothStep(0.f, 1.f, Leg);
	FVector Location = FMath::Lerp(From, To, Ease);
	Location.Z += 24.f * FMath::Sin(PI * Leg);
	const float Size = bExit ? FMath::SmoothStep(0.f, 0.56f, Leg) : 1.f - FMath::SmoothStep(0.44f, 1.f, Leg);
	const FRotator Facing(0, (To - From).Rotation().Yaw, 0);
	GetOwner()->SetActorLocationAndRotation(Location, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	if (Mesh) Mesh->SetRelativeScale3D(PortalMeshScale * FMath::Max(0.005f, Size));

	// Cut camera lag across the discontinuity, keeping its normal glide on both short walks.
	if (bExit && !bSampledExit)
	{
		if (auto* Arm = GetOwner()->FindComponentByClass<USpringArmComponent>())
		{
			Arm->PreviousDesiredLoc += Travel.ExitGate - Travel.EntranceGate;
			Arm->PreviousArmOrigin += Travel.ExitGate - Travel.EntranceGate;
		}
		bSampledExit = true;
	}
	for (UStaticMeshComponent* Surface : GateSurfaces)
	{
		Surface->SetScalarParameterValueOnMaterials(TEXT("Progress"), Alpha);
	}
}

void UBoardPawnMovementComponent::ClearPortalVisuals()
{
	if (!bPortalVisualsActive) return;
	for (UStaticMeshComponent* Surface : GateSurfaces)
	{
		if (IsValid(Surface)) Surface->DestroyComponent();
	}
	GateSurfaces.Reset();
	if (Mesh) Mesh->SetRelativeScale3D(PortalMeshScale);
	bPortalVisualsActive = false;
}

void UBoardPawnMovementComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearPortalVisuals();
	Super::EndPlay(Reason);
}
