#include "slotMachineMechanic.h"
#include "Engine/Engine.h"
#include "Components/ChildActorComponent.h"
#include "GameFramework/Actor.h"
#include "Algo/Sort.h"

USlotMachineMechanic::USlotMachineMechanic()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // only ticks while spinning
}

void USlotMachineMechanic::BeginPlay()
{
	Super::BeginPlay();

	if (Reels.Num() == 0 && GetOwner())
	{
		TArray<UActorComponent*> Tagged = GetOwner()->GetComponentsByTag(USceneComponent::StaticClass(), ReelTag);
		Algo::Sort(Tagged, [](const UActorComponent* A, const UActorComponent* B) { return A->GetName() < B->GetName(); });

		TArray<USceneComponent*> Found;
		for (UActorComponent* C : Tagged)
		{
			Found.Add(Cast<USceneComponent>(C));
		}
		SetReels(Found);

		if (Reels.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: no reels found. Tag the reel components '%s' or call SetReels."),
				*GetOwner()->GetName(), *ReelTag.ToString());
		}
	}
}

void USlotMachineMechanic::SetReels(const TArray<USceneComponent*>& InReels)
{
	Reels.Reset();
	ReelRuntime.Reset();

	for (USceneComponent* Reel : InReels)
	{
		if (!Reel)
		{
			continue;
		}

		// Static components can't move at runtime.
		Reel->SetMobility(EComponentMobility::Movable);
		if (UChildActorComponent* ChildComp = Cast<UChildActorComponent>(Reel))
		{
			if (AActor* Child = ChildComp->GetChildActor())
			{
				if (USceneComponent* ChildRoot = Child->GetRootComponent())
				{
					ChildRoot->SetMobility(EComponentMobility::Movable);
				}
			}
		}

		FSlotReelRuntime Runtime;
		Runtime.BaseRotation = Reel->GetRelativeRotation().Quaternion();
		Reels.Add(Reel);
		ReelRuntime.Add(Runtime);
	}
}

int32 USlotMachineMechanic::Spin()
{
	if (bIsSpinning)
	{
		return 0;
	}

	const int32 Lo = FMath::Min(MinMove, MaxMove);
	const int32 Hi = FMath::Max(MinMove, MaxMove);
	PendingResult = FMath::RandRange(Lo, Hi);

	OnSpinStarted.Broadcast();

	if (Reels.Num() == 0)
	{
		FinishSpin(); // nothing to animate, report straight away
		return PendingResult;
	}

	bIsSpinning = true;
	Elapsed = 0.f;
	for (FSlotReelRuntime& R : ReelRuntime)
	{
		R.Speed = SpinSpeed * FMath::FRandRange(0.85f, 1.15f);
		R.State = ESlotReelState::Spinning;
	}
	SetComponentTickEnabled(true);

	return PendingResult;
}

void USlotMachineMechanic::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bIsSpinning)
	{
		return;
	}

	Elapsed += DeltaTime;
	const float Step = 360.f / FMath::Max(1, SymbolsPerReel);
	const float Dir = SpinSpeed >= 0.f ? 1.f : -1.f;
	bool bAllStopped = true;

	for (int32 i = 0; i < ReelRuntime.Num(); ++i)
	{
		FSlotReelRuntime& R = ReelRuntime[i];

		if (R.State == ESlotReelState::Spinning)
		{
			R.Angle = FMath::Fmod(R.Angle + R.Speed * DeltaTime, 360.f);

			if (Elapsed >= SpinDuration + i * StopDelay)
			{
				// Next symbol boundary in the direction of travel.
				R.TargetAngle = (Dir > 0.f)
					? FMath::CeilToFloat(R.Angle / Step) * Step
					: FMath::FloorToFloat(R.Angle / Step) * Step;
				R.State = ESlotReelState::Settling;
			}
		}
		else if (R.State == ESlotReelState::Settling)
		{
			R.Angle += Dir * SettleSpeed * DeltaTime;
			if ((Dir > 0.f && R.Angle >= R.TargetAngle) || (Dir < 0.f && R.Angle <= R.TargetAngle))
			{
				R.Angle = R.TargetAngle;
				R.State = ESlotReelState::Stopped;
			}
		}

		if (R.State != ESlotReelState::Stopped)
		{
			bAllStopped = false;
		}
		ApplyReelRotation(i);
	}

	if (bAllStopped)
	{
		FinishSpin();
	}
}

void USlotMachineMechanic::ApplyReelRotation(int32 Index)
{
	if (USceneComponent* Reel = Reels[Index])
	{
		const FSlotReelRuntime& R = ReelRuntime[Index];
		const FQuat Spin(SpinAxis.GetSafeNormal(), FMath::DegreesToRadians(R.Angle));
		Reel->SetRelativeRotation(R.BaseRotation * Spin);
	}
}

void USlotMachineMechanic::FinishSpin()
{
	bIsSpinning = false;
	SetComponentTickEnabled(false);

	UE_LOG(LogTemp, Log, TEXT("Slot machine rolled: %d"), PendingResult);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow,
			FString::Printf(TEXT("Move %d tiles"), PendingResult));
	}

	OnSpinFinished.Broadcast(PendingResult);
}
