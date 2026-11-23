#include "SafeSecret.h"
#include "SafeRaceTypes.h"

void FSafeSecret::InitializeCombination(float Start, const int32 (&Legs)[3])
{
	Dial = SafeRules::Wrap(Start);
	float Target = Dial;
	for (int32 Stage = 0; Stage < UE_ARRAY_COUNT(Targets); ++Stage)
	{
		Target = SafeRules::Wrap(Target + SafeRules::Direction(Stage) * Legs[Stage]);
		Targets[Stage] = FMath::RoundToInt(Target) % 100;
	}
}

void FSafeSecret::AdvanceDial(double Time)
{
	// A lost release cannot leave the dial spinning indefinitely.
	const double Until = FMath::Min(Time, LastInput + .35);
	const float Delta = FMath::Max(0.0, Until - IntegratedAt) * SafeRules::Speed * Rotation;
	Dial = SafeRules::Wrap(Dial + Delta);
	if (!FMath::IsNearlyZero(Delta))
	{
		LastDirection = Rotation;
		Travel += FMath::Abs(Delta);
	}
	IntegratedAt = Time;
}

ESafeProximity FSafeSecret::GetProximity(int32 Stage) const
{
	const float Distance = SafeRules::Distance(Dial, Targets[Stage]);
	if (Distance <= SafeRules::LockTolerance) return ESafeProximity::InRange;
	if (Distance <= SafeRules::NearTolerance) return ESafeProximity::Near;
	return ESafeProximity::Far;
}

ESafeLockResult FSafeSecret::TryUnlockStage(int32 Stage)
{
	if (Travel < 1.f) return ESafeLockResult::InsufficientTravel;
	if (LastDirection != SafeRules::Direction(Stage)) return ESafeLockResult::WrongDirection;
	if (GetProximity(Stage) != ESafeProximity::InRange) return ESafeLockResult::WrongNumber;

	Travel = 0;
	LastDirection = 0;
	return ESafeLockResult::Locked;
}
