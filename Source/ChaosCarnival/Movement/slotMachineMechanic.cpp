#include "slotMachineMechanic.h"

ASlotMachineMechanic::ASlotMachineMechanic()
{
	PrimaryActorTick.bCanEverTick = false;
}

int32 ASlotMachineMechanic::Spin()
{
	const int32 Result = FMath::RandRange(MinMove, MaxMove);

	UE_LOG(LogTemp, Log, TEXT("Slot machine rolled: %d"), Result);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow,
			FString::Printf(TEXT("Move %d tiles"), Result));
	}

	OnSpinFinished.Broadcast(Result);
	return Result;
}