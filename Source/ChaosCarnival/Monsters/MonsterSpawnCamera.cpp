#include "Monsters/MonsterSpawnCamera.h"
#include "Monsters/BoardMonster.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"

void UMonsterSpawnCamera::Show(ABoardMonster& Monster, double EndTime)
{
	Subject = &Monster;
	LocalStartTime = GetWorld()->GetTimeSeconds();
	LocalEndTime = EndTime;
	const FVector Focus = Monster.GetActorLocation() + FVector(0, 0, 65);
	const bool bShowMap = Monster.IsA<AThornmantle>();
	const FVector Offset = bShowMap ? FVector(1400, 400, 7800) : FVector(430, 120, 350);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MonsterSpawnCamera), false, &Monster);
	// Try the other sides of the tile when trees or scenery obstruct the first angle.
	double BestDistance = -1;
	for (const FVector& Arm : {Offset, Offset.RotateAngleAxis(90, FVector::UpVector),
	                           Offset.RotateAngleAxis(-90, FVector::UpVector), FVector(-Offset.X, -Offset.Y, Offset.Z),
	                           FVector(1, 0, Offset.Size())})
	{
		FHitResult Hit;
		const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Focus, Focus + Arm, FQuat::Identity,
		                  ECC_Camera, FCollisionShape::MakeSphere(12), Query);
		const FVector Eye = bHit ? Focus + Arm * Hit.Time : Focus + Arm;
		const double Distance = FVector::DistSquared(Focus, Eye);
		if (Distance > BestDistance)
		{
			BestDistance = Distance;
			Location = Eye;
			Rotation = (-Arm).Rotation();
		}
		if (!bHit)
			break;
	}
	ZoomFrom = bShowMap ? Focus + (Location - Focus).GetClampedToMaxSize(650.) : Location;
	EnableModifier();
	CameraOwner->SetGameCameraCutThisFrame();
}

ABoardMonster* UMonsterSpawnCamera::GetShownMonster() const
{
	return IsDisabled() ? nullptr : Subject.Get();
}

bool UMonsterSpawnCamera::ModifyCamera(float DeltaTime, FMinimalViewInfo& POV)
{
	const ABoardMonster* Monster = Subject.Get();
	const double Now = GetWorld()->GetTimeSeconds();
	// A client can receive the camera call while the monster still has its initial Inactive state.
	if (!Monster || Now >= LocalEndTime ||
	    (Monster->State != EMonsterState::Spawning && Monster->State != EMonsterState::SelectingTile &&
	     Monster->State != EMonsterState::Inactive))
	{
		DisableModifier(true);
		CameraOwner->SetGameCameraCutThisFrame();
		return false;
	}
	POV.Location = Location;
	POV.Rotation = Rotation;
	POV.FOV = 58.f;
	if (Monster->IsA<AThornmantle>())
	{
		// Keep the blocked tile centered throughout the pullback, then hold the map view.
		const double Zoom = FMath::SmoothStep(LocalStartTime, FMath::Lerp(LocalStartTime, LocalEndTime, .6), Now);
		POV.Location = FMath::Lerp(ZoomFrom, Location, Zoom);
		POV.FOV = 68.f;
	}
	POV.ProjectionMode = ECameraProjectionMode::Perspective;
	return true;
}
