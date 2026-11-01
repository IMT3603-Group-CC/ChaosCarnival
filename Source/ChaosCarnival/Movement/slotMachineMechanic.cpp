#include "slotMachineMechanic.h"
#include "Engine/Engine.h"
#include "Components/ChildActorComponent.h"
#include "GameFramework/Actor.h"
#include "Algo/Sort.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SlotMachineMechanic"

USlotMachineMechanic::USlotMachineMechanic()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // only ticks while spinning

	ReelSymbols = {
		ESlotSymbol::Apple, ESlotSymbol::Lemon, ESlotSymbol::Strawberry, ESlotSymbol::Grape,
		ESlotSymbol::Watermelon, ESlotSymbol::Clover, ESlotSymbol::Seven
	};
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

void USlotMachineMechanic::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideChoicePrompt();
	Super::EndPlay(EndPlayReason);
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

bool USlotMachineMechanic::Spin()
{
	if (bIsSpinning || bAwaitingChoice)
	{
		return false;
	}

	// A component without reels has nothing to show, so it must not roll or open a prompt.
	if (Reels.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: Spin ignored, this slot machine has no reels."), *GetNameSafe(GetOwner()));
		return false;
	}

	// Only indices that actually have a symbol can land on the payline.
	TArray<int32> Candidates;
	const int32 NumSlots = FMath::Min(FMath::Max(1, SymbolsPerReel), ReelSymbols.Num());
	for (int32 Slot = 0; Slot < NumSlots; ++Slot)
	{
		if (ReelSymbols[Slot] != ESlotSymbol::None)
		{
			Candidates.Add(Slot);
		}
	}
	if (Candidates.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: no symbols set up in ReelSymbols, can't spin."), *GetNameSafe(GetOwner()));
		return false;
	}

	// One symbol per reel.
	const int32 NumResults = Reels.Num();
	RolledSlots.SetNum(NumResults);
	RolledSymbols.SetNum(NumResults);
	for (int32 i = 0; i < NumResults; ++i)
	{
		RolledSlots[i] = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
		RolledSymbols[i] = ReelSymbols[RolledSlots[i]];
	}

	OnSpinStarted.Broadcast();

	bIsSpinning = true;
	Elapsed = 0.f;
	for (FSlotReelRuntime& R : ReelRuntime)
	{
		R.Speed = SpinSpeed * FMath::FRandRange(0.85f, 1.15f);
		R.State = ESlotReelState::Spinning;
	}
	SetComponentTickEnabled(true);

	return true;
}

bool USlotMachineMechanic::ChooseMove(int32 ReelIndex)
{
	if (!bAwaitingChoice || !RolledSymbols.IsValidIndex(ReelIndex))
	{
		return false;
	}

	bAwaitingChoice = false;
	HideChoicePrompt();

	const int32 MoveAmount = GetSymbolValue(RolledSymbols[ReelIndex]);
	UE_LOG(LogTemp, Log, TEXT("Slot machine move chosen: %d"), MoveAmount);
	OnMoveChosen.Broadcast(MoveAmount);
	return true;
}

TArray<int32> USlotMachineMechanic::GetRolledValues() const
{
	TArray<int32> Values;
	for (ESlotSymbol Symbol : RolledSymbols)
	{
		Values.Add(GetSymbolValue(Symbol));
	}
	return Values;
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
	const int32 N = FMath::Max(1, SymbolsPerReel);
	bool bAllStopped = true;

	for (int32 i = 0; i < ReelRuntime.Num(); ++i)
	{
		FSlotReelRuntime& R = ReelRuntime[i];

		if (R.State == ESlotReelState::Spinning)
		{
			R.Angle = FMath::Fmod(R.Angle + R.Speed * DeltaTime, 360.f);

			if (Elapsed >= SpinDuration + i * StopDelay)
			{
				// Work out the angle that puts the rolled symbol on the payline for this reel.
				const int32 Rest = ReelRestSymbol.IsValidIndex(i) ? ReelRestSymbol[i] : 0;
				const int32 SymbolSteps = ((RolledSlots[i] - Rest) % N + N) % N; // symbols to rotate from rest
				const float Wanted = Dir * SymbolSteps * Step;

				// Forward distance from the current angle to that symbol.
				float Ahead = FMath::Fmod(Dir * (Wanted - R.Angle), 360.f);
				if (Ahead < 0.f)
				{
					Ahead += 360.f;
				}
				if (Ahead < 2.f * Step)
				{
					Ahead += 360.f; // leave room to slow down
				}
				Ahead += 360.f * ExtraTurnsWhenStopping;

				R.StartAngle = R.Angle;
				R.TargetAngle = R.Angle + Dir * Ahead;
				R.SettleElapsed = 0.f;
				// Ease-out with exponent 3 starts at 3*dist/T, so this keeps the speed continuous.
				R.SettleDuration = 3.f * Ahead / FMath::Max(1.f, FMath::Abs(R.Speed));
				R.State = ESlotReelState::Settling;
			}
		}
		else if (R.State == ESlotReelState::Settling)
		{
			R.SettleElapsed += DeltaTime;
			const float Alpha = FMath::Clamp(R.SettleElapsed / R.SettleDuration, 0.f, 1.f);
			R.Angle = FMath::InterpEaseOut(R.StartAngle, R.TargetAngle, Alpha, 3.f);

			if (Alpha >= 1.f)
			{
				R.Angle = FMath::Fmod(R.TargetAngle, 360.f);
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
	bAwaitingChoice = true;
	SetComponentTickEnabled(false);

	const TArray<int32> Values = GetRolledValues();
	const FString ValuesText = FString::JoinBy(Values, TEXT(", "), [](int32 V) { return FString::FromInt(V); });

	UE_LOG(LogTemp, Log, TEXT("Slot machine rolled: %s"), *ValuesText);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow, FString::Printf(TEXT("Rolled %s"), *ValuesText));
	}

	OnSpinFinished.Broadcast(Values);

	if (bShowChoicePrompt && bAwaitingChoice) // a listener may already have chosen
	{
		// Give the player a moment to see where the reels stopped.
		if (ChoicePromptDelay > 0.f && GetWorld())
		{
			GetWorld()->GetTimerManager().SetTimer(ChoicePromptTimer, this, &USlotMachineMechanic::ShowChoicePrompt, ChoicePromptDelay, false);
		}
		else
		{
			ShowChoicePrompt();
		}
	}
}

void USlotMachineMechanic::ShowChoicePrompt()
{
	if (!bAwaitingChoice)
	{
		return; // already chosen while waiting for the delay
	}

	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	HideChoicePrompt();

	// One button per reel showing the symbol and its value.
	TWeakObjectPtr<USlotMachineMechanic> WeakThis(this);
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	for (int32 i = 0; i < RolledSymbols.Num(); ++i)
	{
		const ESlotSymbol Symbol = RolledSymbols[i];
		Buttons->AddSlot()
		.AutoWidth()
		.Padding(8.f)
		[
			SNew(SButton)
			.ContentPadding(FMargin(20.f, 12.f))
			.OnClicked_Lambda([WeakThis, i]()
			{
				if (WeakThis.IsValid())
				{
					WeakThis->ChooseMove(i);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Justification(ETextJustify::Center)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
				.Text(FText::Format(LOCTEXT("ChoiceButton", "{0}\n{1}"),
					UEnum::GetDisplayValueAsText(Symbol), FText::AsNumber(GetSymbolValue(Symbol))))
			]
		];
	}

	ChoicePrompt = SNew(SBox)
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.8f))
		.Padding(24.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 12.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
				.Text(LOCTEXT("ChoiceTitle", "Choose how many tiles to move"))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				Buttons
			]
		]
	];

	Viewport->AddViewportWidgetContent(ChoicePrompt.ToSharedRef(), 100);

	// The player needs a cursor to click the buttons.
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		bPrevShowMouseCursor = PC->ShouldShowMouseCursor();
		PC->SetShowMouseCursor(true);
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(ChoicePrompt);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
	}
}

void USlotMachineMechanic::HideChoicePrompt()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChoicePromptTimer);
	}

	if (!ChoicePrompt.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(ChoicePrompt.ToSharedRef());
	}
	if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
	{
		PC->SetShowMouseCursor(bPrevShowMouseCursor);
		PC->SetInputMode(FInputModeGameOnly());
	}
	ChoicePrompt.Reset();
}

#undef LOCTEXT_NAMESPACE
