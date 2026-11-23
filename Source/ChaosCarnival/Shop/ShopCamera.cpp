#include "Shop/ShopCamera.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AShopCamera::AShopCamera()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
	GetCameraComponent()->bConstrainAspectRatio = false;
	GetCameraComponent()->SetFieldOfView(70.f);
}

AActor* AShopCamera::FindNearestStall(const UWorld* World, const FVector& Location, float Radius, UClass* StallClass)
{
	if (!World || !StallClass)
	{
		return nullptr;
	}

	AActor* Nearest = nullptr;
	float NearestDistSq = FMath::Square(Radius);
	for (TActorIterator<AActor> It(World, StallClass); It; ++It)
	{
		const float DistSq = FVector::DistSquared(It->GetActorLocation(), Location);
		if (DistSq < NearestDistSq)
		{
			Nearest = *It;
			NearestDistSq = DistSq;
		}
	}
	return Nearest;
}

void AShopCamera::Frame(const AActor* ShopTile, const AActor* Stall, const FVector& ViewFrom, const TArray<const AActor*>& Ignore)
{
	IgnoredActors.Reset();
	for (const AActor* Actor : Ignore)
	{
		IgnoredActors.Add(Actor);
	}

	const FVector TileLocation = ShopTile ? ShopTile->GetActorLocation() : ViewFrom;
	if (Stall)
	{
		// The middle of the stall, looked at from the tile's side: the side that faces the path.
		// All components count: stall meshes may have no collision.
		FVector Extent;
		Stall->GetActorBounds(false, Focus, Extent);
		if (Extent.IsNearlyZero())
		{
			Focus = Stall->GetActorLocation() + FVector(0, 0, 150.f);
			Extent = FVector(150.f);
		}
		FocusRadius = Extent.Size2D();
		Front = (TileLocation - Focus).GetSafeNormal2D();
		IgnoredActors.Add(Stall);
	}
	else
	{
		// No stall: frame the tile from the side the player was looking from.
		Focus = TileLocation + FVector(0, 0, 100.f);
		FocusRadius = 150.f;
		Front = (ViewFrom - TileLocation).GetSafeNormal2D();
	}
	if (Front.IsNearlyZero())
	{
		Front = FVector::ForwardVector;
	}
	if (ShopTile)
	{
		IgnoredActors.Add(ShopTile);
	}

	Elapsed = 0.f;
	UpdateShot();
}

void AShopCamera::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;
	UpdateShot();
}

void AShopCamera::UpdateShot()
{
	// Eases out: quick at first, then settles.
	const float Alpha = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Elapsed / SwingSeconds, 0.f, 1.f), 2.f);
	const float Angle = StartAngle - SwingAngle * Alpha;
	const float Dist = Distance * (1.f - PushIn * Alpha);
	const FVector Direction = Front.RotateAngleAxis(Angle, FVector::UpVector);
	FVector Location = Focus + Direction * Dist + FVector(0, 0, Height);

	// Trees or walls between the shop and the camera: move in front of them.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShopCamera), false, this);
	for (const TWeakObjectPtr<const AActor>& Actor : IgnoredActors)
	{
		if (Actor.IsValid())
		{
			Params.AddIgnoredActor(Actor.Get());
		}
	}
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Focus, Location, ECC_Camera, Params))
	{
		const float MinDistance = FocusRadius + 50.f;
		const FVector ToCamera = Location - Focus;
		const float Allowed = FMath::Max((Hit.Location - Focus).Size() - 30.f, MinDistance);
		Location = Focus + ToCamera.GetSafeNormal() * FMath::Min(Allowed, ToCamera.Size());
	}

	// Aim a little to the right of the shop, so it sits in the left part of the screen, clear of the shop menu.
	const FRotator AtFocus = (Focus - Location).Rotation();
	const FVector Right = FRotationMatrix(AtFocus).GetUnitAxis(EAxis::Y);
	const FVector AimAt = Focus + Right * (Focus - Location).Size() * ScreenOffset;
	SetActorLocationAndRotation(Location, (AimAt - Location).Rotation());
}
