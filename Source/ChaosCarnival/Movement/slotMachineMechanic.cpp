#include "slotMachineMechanic.h"
#include "Engine/Engine.h"

USlotMachineMechanic::USlotMachineMechanic()
{
	PrimaryComponentTick.bCanEverTick = false;
}

int32 USlotMachineMechanic::Spin()
{
	const int32 Lo = FMath::Min(MinMove, MaxMove);
	const int32 Hi = FMath::Max(MinMove, MaxMove);
	const int32 Result = FMath::RandRange(Lo, Hi);

	UE_LOG(LogTemp, Log, TEXT("Slot machine rolled: %d"), Result);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow,
			FString::Printf(TEXT("Move %d tiles"), Result));
	}

	OnSpinFinished.Broadcast(Result);
	return Result;
}
