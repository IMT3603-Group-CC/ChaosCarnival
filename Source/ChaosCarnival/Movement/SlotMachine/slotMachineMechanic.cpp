#include "slotMachineMechanic.h"
#include "SlotSymbolTypes.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Engine/Engine.h"
#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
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

namespace
{
	/** World-space box around everything visible on a reel: the component, its children and any child actor. */
	FBox GetReelVisualBounds(USceneComponent* Reel)
	{
		FBox Box(ForceInit);
		auto AddComponent = [&Box](USceneComponent* Comp)
		{
			if (const UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
			{
				if (Prim->IsRegistered())
				{
					Box += Prim->Bounds.GetBox();
				}
			}
		};

		AddComponent(Reel);
		TArray<USceneComponent*> Children;
		Reel->GetChildrenComponents(true, Children);
		for (USceneComponent* Child : Children)
		{
			AddComponent(Child);
		}

		if (const UChildActorComponent* ChildComp = Cast<UChildActorComponent>(Reel))
		{
			if (const AActor* ChildActor = ChildComp->GetChildActor())
			{
				Box += ChildActor->GetComponentsBoundingBox(true);
			}
		}
		return Box;
	}

	/** Every mesh that draws a reel: the component, its children and any child actor's meshes. */
	TArray<UMeshComponent*> GetReelMeshes(USceneComponent* Reel)
	{
		TArray<USceneComponent*> Candidates;
		Candidates.Add(Reel);
		Reel->GetChildrenComponents(true, Candidates);

		if (const UChildActorComponent* ChildComp = Cast<UChildActorComponent>(Reel))
		{
			if (const AActor* ChildActor = ChildComp->GetChildActor())
			{
				TArray<USceneComponent*> ChildComponents;
				ChildActor->GetComponents(ChildComponents);
				Candidates.Append(ChildComponents);
			}
		}

		TArray<UMeshComponent*> Meshes;
		for (USceneComponent* Comp : Candidates)
		{
			if (UMeshComponent* Mesh = Cast<UMeshComponent>(Comp))
			{
				Meshes.AddUnique(Mesh);
			}
		}
		return Meshes;
	}

	/**
	 * Picks one row from Candidates, where each row counts as much as its symbol's weight
	 * in USlotSymbolLibrary. Falls back to a uniform pick if every weight is 0.
	 */
	int32 PickWeightedRow(const TArray<int32>& Candidates, const TArray<ESlotSymbol>& Symbols)
	{
		float TotalWeight = 0.f;
		for (int32 Candidate : Candidates)
		{
			TotalWeight += USlotSymbolLibrary::GetWeight(Symbols[Candidate]);
		}

		if (TotalWeight <= 0.f)
		{
			return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
		}

		float Roll = FMath::FRandRange(0.f, TotalWeight);
		for (int32 Candidate : Candidates)
		{
			const float Weight = USlotSymbolLibrary::GetWeight(Symbols[Candidate]);
			if (Roll < Weight)
			{
				return Candidate;
			}
			Roll -= Weight;
		}
		return Candidates.Last(); // float rounding fallback
	}
}

USlotMachineMechanic::USlotMachineMechanic()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // only ticks while spinning

	ReelMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Casino_Free/Materials/M_SlotReel.M_SlotReel")));

	// The four fruit columns of T_Slots, top to bottom. Icons without a value (cherry, orange, crown,
	// banana, diamond) are None so they scroll past but never land on the middle row. Plum counts as Grape.
	// Which symbol lands is decided by the weights in USlotSymbolLibrary (SlotSymbolTypes.cpp).
	using enum ESlotSymbol;
	ReelStrips = {
		{ { Seven, Apple, Lemon, None, Grape, Strawberry, None, Clover, None, Watermelon, None, None } },
		{ { Grape, Watermelon, None, Clover, None, None, Apple, None, None, Seven, Strawberry, Lemon } },
		{ { Lemon, Clover, Strawberry, None, Apple, None, Grape, Seven, Watermelon, None, None, None } },
		{ { Watermelon, Apple, None, None, Seven, Clover, None, Lemon, None, Strawberry, Grape, None } },
	};
}

void USlotMachineMechanic::BeginPlay()
{
	Super::BeginPlay();

	if (Reels.Num() == 0 && GetOwner())
	{
		TArray<UActorComponent*> Tagged = GetOwner()->GetComponentsByTag(USceneComponent::StaticClass(), ReelTag);

		// Order the reels left to right so they match ReelStrips.
		const FTransform OwnerTransform = GetOwner()->GetActorTransform();
		TArray<TPair<float, USceneComponent*>> Sorted;
		for (UActorComponent* C : Tagged)
		{
			USceneComponent* Reel = Cast<USceneComponent>(C);
			const FBox Bounds = GetReelVisualBounds(Reel);
			const FVector Center = Bounds.IsValid ? Bounds.GetCenter() : Reel->GetComponentLocation();
			Sorted.Emplace(OwnerTransform.InverseTransformPosition(Center).X, Reel);
		}
		Algo::SortBy(Sorted, [](const TPair<float, USceneComponent*>& Pair) { return Pair.Key; });

		TArray<USceneComponent*> Found;
		for (const TPair<float, USceneComponent*>& Pair : Sorted)
		{
			Found.Add(Pair.Value);
		}
		SetReels(Found);

		if (Reels.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: no reels found. Tag the reel components '%s' or call SetReels."),
				*GetOwner()->GetName(), *ReelTag.ToString());
		}
	}

	// Every machine animates the server's spins from the replicated spin state.
	// On clients the game state exists before level actors begin play.
	if (AChaosCarnivalGameState* ChaosGameState = GetWorld() ? GetWorld()->GetGameState<AChaosCarnivalGameState>() : nullptr)
	{
		SpinStateChangedHandle = ChaosGameState->OnSlotSpinStateChanged.AddUObject(this, &USlotMachineMechanic::ApplyReplicatedSpinState);
		BoundGameState = ChaosGameState;

		// A player who joins after a spin sees its result (or the rest of it) straight away.
		ApplyReplicatedSpinState(ChaosGameState->GetSlotSpinState());
	}
	else if (!HasGameAuthority())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: no ChaosCarnivalGameState, this client cannot show the slot machine's spins."),
			*GetNameSafe(GetOwner()));
	}
}

void USlotMachineMechanic::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AChaosCarnivalGameState* ChaosGameState = BoundGameState.Get())
	{
		ChaosGameState->OnSlotSpinStateChanged.Remove(SpinStateChangedHandle);
	}
	BoundGameState.Reset();
	SpinStateChangedHandle.Reset();

	HideChoicePrompt();
	Super::EndPlay(EndPlayReason);
}

void USlotMachineMechanic::SetReels(const TArray<USceneComponent*>& InReels)
{
	Reels.Reset();
	ReelRuntime.Reset();

	UMaterialInterface* ScrollMaterial = ReelMaterial.IsNull() ? nullptr : ReelMaterial.LoadSynchronous();
	if (!ReelMaterial.IsNull() && !ScrollMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: reel material %s not found, reels will not scroll."),
			*GetNameSafe(GetOwner()), *ReelMaterial.ToString());
	}

	for (USceneComponent* Reel : InReels)
	{
		if (!Reel)
		{
			continue;
		}

		// The reels stay in place; the symbols move by scrolling the texture on each reel mesh.
		FSlotReelRuntime Runtime;
		for (UMeshComponent* Mesh : GetReelMeshes(Reel))
		{
			for (int32 Element = 0; Element < Mesh->GetNumMaterials(); ++Element)
			{
				if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Element, ScrollMaterial))
				{
					Runtime.Materials.Add(MID);
				}
			}
		}
		if (Runtime.Materials.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: reel %s has no mesh to scroll."), *GetNameSafe(GetOwner()), *Reel->GetName());
		}

		Reels.Add(Reel);
		ReelRuntime.Add(Runtime);
		ApplyReelScroll(ReelRuntime.Num() - 1);
	}
}

const FSlotReelStrip* USlotMachineMechanic::GetStrip(int32 ReelIndex) const
{
	if (ReelStrips.Num() == 0)
	{
		return nullptr;
	}
	return &ReelStrips[FMath::Min(ReelIndex, ReelStrips.Num() - 1)];
}

bool USlotMachineMechanic::Spin()
{
	// Only the server rolls. Clients show the server's spin from the replicated spin state.
	if (!HasGameAuthority())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: Spin ignored on a client, only the server spins the slot machine."), *GetNameSafe(GetOwner()));
		return false;
	}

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

	// One symbol per reel, picked by weight from the rows of that reel's strip that have a value.
	const int32 NumResults = Reels.Num();
	TArray<int32> NewSlots;
	TArray<ESlotSymbol> NewSymbols;
	for (int32 i = 0; i < NumResults; ++i)
	{
		const FSlotReelStrip* Strip = GetStrip(i);
		TArray<int32> Candidates;
		const int32 NumRows = Strip ? FMath::Min(FMath::Max(1, SymbolsPerReel), Strip->Symbols.Num()) : 0;
		for (int32 Row = 0; Row < NumRows; ++Row)
		{
			if (Strip->Symbols[Row] != ESlotSymbol::None)
			{
				Candidates.Add(Row);
			}
		}
		if (Candidates.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: reel %d has no symbols in ReelStrips, can't spin."), *GetNameSafe(GetOwner()), i);
			return false;
		}

		const int32 Row = PickWeightedRow(Candidates, Strip->Symbols);
		NewSlots.Add(Row);
		NewSymbols.Add(Strip->Symbols[Row]);
	}
	RolledSlots = MoveTemp(NewSlots);
	RolledSymbols = MoveTemp(NewSymbols);

	// Everything another machine needs to play exactly this spin, including the random speeds.
	FSlotSpinState NewState;
	NewState.SpinId = SpinState.SpinId + 1;
	NewState.RolledSymbols = RolledSymbols;
	NewState.RolledRows = RolledSlots;
	NewState.StartServerTime = GetServerTimeSeconds();
	for (const FSlotReelRuntime& R : ReelRuntime)
	{
		NewState.ReelSpeeds.Add(SpinSpeed * FMath::FRandRange(0.85f, 1.15f));
		NewState.ReelStartPositions.Add(R.Position);
	}
	SpinState = MoveTemp(NewState);
	PublishSpinState();

	OnSpinStarted.Broadcast();

	bIsSpinning = true;
	StartVisualSpin(SpinState, 0.f);

	return true;
}

bool USlotMachineMechanic::ChooseMove(int32 ReelIndex)
{
	// The choice is game logic: clients send it to the server (ServerChooseSlotValue) instead.
	if (!HasGameAuthority() || !bAwaitingChoice || !RolledSymbols.IsValidIndex(ReelIndex))
	{
		return false;
	}

	bAwaitingChoice = false;
	SpinState.bAwaitingChoice = false;
	PublishSpinState();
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

	if (!bVisualSpinActive)
	{
		return;
	}

	VisualElapsed += DeltaTime;
	UpdateReelPositions();

	if (VisualElapsed >= VisualDuration)
	{
		FinishVisualSpin();
	}
}

bool USlotMachineMechanic::HasGameAuthority() const
{
	return GetNetMode() != NM_Client && !bActAsClientForTests;
}

double USlotMachineMechanic::GetServerTimeSeconds() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0;
	}
	const AGameStateBase* GameState = World->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

void USlotMachineMechanic::PublishSpinState()
{
	if (!HasGameAuthority())
	{
		return;
	}

	// Without a ChaosCarnivalGameState (e.g. automation tests) only this machine shows the spin.
	if (AChaosCarnivalGameState* ChaosGameState = GetWorld() ? GetWorld()->GetGameState<AChaosCarnivalGameState>() : nullptr)
	{
		ChaosGameState->SetSlotSpinState(SpinState);
	}
}

void USlotMachineMechanic::ApplyReplicatedSpinState(const FSlotSpinState& NewState)
{
	// The server already shows its own spin; the game state echoes it back here.
	if (HasGameAuthority())
	{
		return;
	}

	const bool bNewSpin = NewState.SpinId != SpinState.SpinId;
	SpinState = NewState;

	// Read-only mirrors of the server for Blueprints and UI. ChooseMove stays server only.
	RolledSymbols = NewState.RolledSymbols;
	RolledSlots = NewState.RolledRows;
	bAwaitingChoice = NewState.bAwaitingChoice;

	if (!bNewSpin || NewState.SpinId == 0)
	{
		return;
	}

	// Catch up to the server: a late joiner or a slow update lands on the same frame of the animation,
	// or on the final symbols if the spin is already over.
	const float CatchUp = static_cast<float>(FMath::Max(0.0, GetServerTimeSeconds() - NewState.StartServerTime));
	bIsSpinning = true;
	StartVisualSpin(NewState, CatchUp);
}

void USlotMachineMechanic::StartVisualSpin(const FSlotSpinState& State, float InitialElapsed)
{
	const int32 N = FMath::Max(1, SymbolsPerReel);
	VisualDuration = 0.f;
	for (int32 i = 0; i < ReelRuntime.Num(); ++i)
	{
		FSlotReelRuntime& R = ReelRuntime[i];
		const float StartPosition = State.ReelStartPositions.IsValidIndex(i) ? State.ReelStartPositions[i] : R.Position;
		const float Speed = State.ReelSpeeds.IsValidIndex(i) ? State.ReelSpeeds[i] : 0.f;
		const int32 Row = State.RolledRows.IsValidIndex(i) ? State.RolledRows[i] : INDEX_NONE;
		R.Motion = FSlotReelMotion::Make(StartPosition, Speed, SpinDuration + i * StopDelay, Row,
			MiddleRowAtRest, N, ExtraLoopsWhenStopping);
		VisualDuration = FMath::Max(VisualDuration, R.Motion.GetEndTime());
	}

	VisualElapsed = FMath::Max(0.f, InitialElapsed);
	bVisualSpinActive = true;
	UpdateReelPositions();

	if (VisualElapsed >= VisualDuration)
	{
		FinishVisualSpin();
	}
	else
	{
		SetComponentTickEnabled(true);
	}
}

void USlotMachineMechanic::UpdateReelPositions()
{
	const int32 N = FMath::Max(1, SymbolsPerReel);
	for (int32 i = 0; i < ReelRuntime.Num(); ++i)
	{
		ReelRuntime[i].Position = ReelRuntime[i].Motion.Evaluate(VisualElapsed, N);
		ApplyReelScroll(i);
	}
}

void USlotMachineMechanic::FinishVisualSpin()
{
	bVisualSpinActive = false;
	SetComponentTickEnabled(false);

	// Land exactly on the final symbols.
	VisualElapsed = FMath::Max(VisualElapsed, VisualDuration);
	UpdateReelPositions();

	if (HasGameAuthority())
	{
		FinishSpin();
	}
	else
	{
		bIsSpinning = false;
	}

	OnVisualSpinFinished.Broadcast(SpinState.SpinId);
}

void USlotMachineMechanic::ApplyReelScroll(int32 Index)
{
	const FSlotReelRuntime& R = ReelRuntime[Index];
	// Moving the texture up by one symbol height shows the strip one symbol further down.
	const float Offset = FMath::Frac(-R.Position / FMath::Max(1, SymbolsPerReel));
	for (const TWeakObjectPtr<UMaterialInstanceDynamic>& MID : R.Materials)
	{
		if (MID.IsValid())
		{
			MID->SetScalarParameterValue(ScrollParameterName, Offset);
		}
	}
}

void USlotMachineMechanic::FinishSpin()
{
	bIsSpinning = false;
	bAwaitingChoice = true;
	SpinState.bAwaitingChoice = true;
	PublishSpinState();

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