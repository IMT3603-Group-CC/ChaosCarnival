#pragma once

#include "Camera/CameraModifier.h"
#include "MonsterSpawnCamera.generated.h"

class ABoardMonster;

/**
 * @brief Temporarily overrides the local camera view while leaving the board's view target intact.
 * Hunters and chargers get a close shot. Thornmantle's shot pulls back to show the affected route.
 */
UCLASS()
class UMonsterSpawnCamera : public UCameraModifier
{
	GENERATED_BODY()
public:
	/**
	 * @brief Frames the spawn tile, replacing any cutaway already in progress.
	 * @param Monster Subject to frame and track for the duration of the reveal.
	 * @param EndTime Absolute deadline in local world seconds, converted from the server deadline by the monster.
	 */
	void Show(ABoardMonster& Monster, double EndTime);

	/** @return The subject for the HUD's spawn caption, or null when the cutaway is inactive. */
	ABoardMonster* GetShownMonster() const;

	/** @brief Releases the view when the reveal expires, the subject disappears or the monster starts acting. */
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& POV) override;
private:
	TWeakObjectPtr<ABoardMonster> Subject;
	FVector ZoomFrom = FVector::ZeroVector;
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	double LocalStartTime = 0;
	double LocalEndTime = 0;
};
