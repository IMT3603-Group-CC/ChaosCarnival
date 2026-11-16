#include "SlotSpinState.h"

namespace
{
	float WrapPosition(float Position, int32 NumSymbols)
	{
		const float N = static_cast<float>(FMath::Max(1, NumSymbols));
		const float Wrapped = FMath::Fmod(Position, N);
		return Wrapped < 0.f ? Wrapped + N : Wrapped;
	}
}

FSlotReelMotion FSlotReelMotion::Make(float InStartPosition, float InSpeed, float InStopTime, int32 RolledRow,
	int32 MiddleRowAtRest, int32 NumSymbols, int32 ExtraLoops)
{
	const int32 N = FMath::Max(1, NumSymbols);

	FSlotReelMotion Motion;
	Motion.StartPosition = WrapPosition(InStartPosition, N);
	if (RolledRow == INDEX_NONE || InSpeed <= 0.f)
	{
		// Nothing rolled for this reel: it stays where it is.
		Motion.StopPosition = Motion.StartPosition;
		Motion.TargetPosition = Motion.StartPosition;
		return Motion;
	}

	Motion.Speed = InSpeed;
	Motion.StopTime = FMath::Max(0.f, InStopTime);
	Motion.StopPosition = WrapPosition(Motion.StartPosition + Motion.Speed * Motion.StopTime, N);

	// Scrolling down by one symbol moves the row above into the middle, so the rolled row
	// is in the middle at position (MiddleRowAtRest - row).
	const int32 Wanted = ((MiddleRowAtRest - RolledRow) % N + N) % N;

	// Downward distance from the stop position to that symbol.
	float Ahead = WrapPosition(Wanted - Motion.StopPosition, N);
	if (Ahead < 2.f)
	{
		Ahead += N; // leave room to slow down
	}
	Ahead += N * FMath::Max(0, ExtraLoops);

	Motion.TargetPosition = Motion.StopPosition + Ahead;
	// Ease-out with exponent 3 starts at 3*dist/T, so this keeps the speed continuous.
	Motion.SettleDuration = 3.f * Ahead / FMath::Max(1.f, Motion.Speed);
	return Motion;
}

float FSlotReelMotion::Evaluate(float Time, int32 NumSymbols) const
{
	if (Time <= 0.f)
	{
		return StartPosition;
	}
	if (Time < StopTime)
	{
		return WrapPosition(StartPosition + Speed * Time, NumSymbols);
	}
	if (Time < GetEndTime() && SettleDuration > 0.f)
	{
		const float Alpha = FMath::Clamp((Time - StopTime) / SettleDuration, 0.f, 1.f);
		return WrapPosition(FMath::InterpEaseOut(StopPosition, TargetPosition, Alpha, 3.f), NumSymbols);
	}
	return WrapPosition(TargetPosition, NumSymbols);
}
