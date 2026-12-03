#pragma once

#include "CoreMinimal.h"
#include "SafeRaceTypes.generated.h"

UENUM(BlueprintType)
enum class ESafeRacePhase : uint8 { WaitingForPlayers, Preparing, Countdown, Active, Finished, CleaningUp };

UENUM(BlueprintType)
enum class ESafeStatus : uint8 { Waiting, Ready, Cracking, Failed, Disconnected, Winner, Finished };

UENUM()
enum class ESafeProximity : uint8 { Far, Near, InRange };

UENUM()
enum class ESafeLockResult : uint8 { Locked, InsufficientTravel, WrongDirection, WrongNumber };

USTRUCT(BlueprintType)
struct FSafeStanding
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) int32 Slot = 0;
	UPROPERTY(BlueprintReadOnly) int32 Stage = 0;
	UPROPERTY(BlueprintReadOnly) int32 Rank = 1;
	UPROPERTY(BlueprintReadOnly) double StageTime = 0;
	UPROPERTY(BlueprintReadOnly) double Deadline = 0;
	UPROPERTY(BlueprintReadOnly) ESafeStatus Status = ESafeStatus::Waiting;
};

namespace SafeRules
{
	constexpr int32 MinPlayers = 2;
	constexpr int32 MaxPlayers = 4;
	constexpr bool SupportsPlayerCount(int32 Count) { return Count >= MinPlayers && Count <= MaxPlayers; }
	constexpr int32 MissPenaltySeconds = 3;
	constexpr float LockTolerance = 2.f;
	constexpr float NearTolerance = 4.f;
	constexpr float Speed = 12.f;
	constexpr double Duration = 60.0;
	/** Normalizes a dial reading to [0, 100), including negative turns and multiple revolutions. */
	inline float Wrap(float Value) { return FMath::Fmod(FMath::Fmod(Value, 100.f) + 100.f, 100.f); }
	/** Returns the shorter arc between two readings in dial divisions, including across zero. */
	inline float Distance(float A, float B) { const float D = FMath::Abs(Wrap(A) - Wrap(B)); return FMath::Min(D, 100.f - D); }
	/** Returns the required rotation sign for a zero-based stage in the right-left-right combination. */
	inline int32 Direction(int32 Stage) { return Stage == 1 ? -1 : 1; }
	/** Ranks by most locks, then earliest stage time, then lowest slot for a deterministic tie break. */
	inline bool Before(const FSafeStanding& A, const FSafeStanding& B)
	{
		if (A.Stage != B.Stage) return A.Stage > B.Stage;
		if (A.StageTime != B.StageTime) return A.StageTime < B.StageTime;
		return A.Slot < B.Slot;
	}
}
