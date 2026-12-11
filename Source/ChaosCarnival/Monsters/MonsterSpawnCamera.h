#pragma once

#include "Camera/CameraModifier.h"
#include "MonsterSpawnCamera.generated.h"

class ABoardMonster;

/** A brief cutaway over the existing board camera, including when its view target changes. */
UCLASS()
class UMonsterSpawnCamera : public UCameraModifier
{
	GENERATED_BODY()
public:
	void Show(ABoardMonster& Monster, double EndTime);
	ABoardMonster* GetShownMonster() const;
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& POV) override;
private:
	TWeakObjectPtr<ABoardMonster> Subject;
	FVector ZoomFrom = FVector::ZeroVector;
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	double LocalStartTime = 0;
	double LocalEndTime = 0;
};
