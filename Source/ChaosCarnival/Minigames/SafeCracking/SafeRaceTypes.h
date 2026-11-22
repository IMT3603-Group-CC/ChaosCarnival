#pragma once

#include "CoreMinimal.h"
#include "SafeRaceTypes.generated.h"

UENUM(BlueprintType)
enum class ESafeRacePhase : uint8 { WaitingForPlayers, Preparing, Countdown, Active, Finished, CleaningUp };

UENUM(BlueprintType)
enum class ESafeStatus : uint8 { Waiting, Ready, Cracking, Failed, Disconnected, Winner, Finished };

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
	constexpr float Speed = 12.f;
	constexpr double Duration = 60.0;
	inline float Wrap(float Value) { return FMath::Fmod(FMath::Fmod(Value, 100.f) + 100.f, 100.f); }
	inline float Distance(float A, float B) { const float D = FMath::Abs(Wrap(A) - Wrap(B)); return FMath::Min(D, 100.f - D); }
	inline int32 Direction(int32 Stage) { return Stage == 1 ? -1 : 1; }
	inline bool Before(const FSafeStanding& A, const FSafeStanding& B)
	{
		if (A.Stage != B.Stage) return A.Stage > B.Stage;
		if (A.StageTime != B.StageTime) return A.StageTime < B.StageTime;
		return A.Slot < B.Slot;
	}
}
