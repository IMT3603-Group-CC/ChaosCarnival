#pragma once

#include "CoreMinimal.h"
#include "SafeRaceTypes.h"

class ASafeCrackingPawn;

// Never reflected or replicated: even the owning client receives only proximity feedback.
struct FSafeSecret
{
	/** Builds three private targets from a starting offset and the race's shared travel distances. */
	void InitializeCombination(float Start, const int32 (&Legs)[3]);
	/** Integrates held rotation up to the supplied server time in seconds, limiting travel after input goes stale. */
	void AdvanceDial(double Time);
	/** Classifies circular distance to the current zero-based stage target for the owning player's cues. */
	ESafeProximity GetProximity(int32 Stage) const;
	/** Checks travel, direction and target distance for the current stage. Success clears travel for the next lock. */
	ESafeLockResult TryUnlockStage(int32 Stage);

	int32 Targets[3] = {};
	float Dial = 0;
	int8 Rotation = 0;
	int8 LastDirection = 0;
	float Travel = 0;
	double IntegratedAt = 0;
	double LastInput = 0;
	double LastConfirm = -1;
	uint32 RotationSequence = 0;
	uint32 ConfirmationSequence = 0;
	TWeakObjectPtr<ASafeCrackingPawn> Pawn;
};
