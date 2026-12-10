#include "slotMachineMechanic.h"
#include "SlotSymbolTypes.h"
#include "Audio/GameSounds.h"
#include "Components/AudioComponent.h"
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
#include "Net/UnrealNetwork.h"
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

	// The server rolls; the result is sent to every player's machine so their reels spin too.
	SetIsReplicatedByDefault(true);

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

void USlotMachineMechanic::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(USlotMachineMechanic, SpinState);
}

void USlotMachineMechanic::BeginPlay()
{
	Super::BeginPlay();

	// The slot machine is a StaticMeshActor placed in the map, which doesn't replicate by default. The spin result can
	// only reach the players' machines if the actor replicates. Always relevant, so players far from it (e.g. in a
	// minigame) still get the spin.
	AActor* Owner = GetOwner();
	if (Owner && Owner->HasAuthority())
	{
		Owner->bAlwaysRelevant = true;
		Owner->SetReplicates(true);
		SetIsReplicated(true);
	}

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
}

void USlotMachineMechanic::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideChoicePrompt();
	HideJackpotBanner();
	StopSpinSound();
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
	if (bIsSpinning || bAwaitingChoice)
	{
		return false;
	}

	// Only the server rolls. The players' machines spin when the result reaches them (OnRep_SpinState).
	if (GetOwner() && !GetOwner()->HasAuthority())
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
	Jackpot = USlotSymbolLibrary::GetJackpot(RolledSymbols);

	// Send the result to the players' machines.
	SpinState.Slots = RolledSlots;
	++SpinState.SpinCount;
	GetOwner()->ForceNetUpdate();

	StartReelAnimation();
	return true;
}

/**
 * Starts the reels spinning towards RolledSlots. Runs on the server and on every player's machine.
 */
void USlotMachineMechanic::StartReelAnimation()
{
	OnSpinStarted.Broadcast();

	// The lever, then the reels whirring until they stop.
	const UGameSounds& Sounds = UGameSounds::Get();
	UGameSounds::Play(this, Sounds.SlotLever);
	StopSpinSound();
	SpinSound = UGameSounds::Play(this, Sounds.SlotSpin);

	bIsSpinning = true;
	Elapsed = 0.f;
	for (FSlotReelRuntime& R : ReelRuntime)
	{
		R.Speed = SpinSpeed * FMath::FRandRange(0.85f, 1.15f);
		R.State = ESlotReelState::Spinning;
	}
	SetComponentTickEnabled(true);
}

/**
 * Called on a player's machine when the server spun. Spins this machine's reels to the same symbols.
 */
void USlotMachineMechanic::OnRep_SpinState()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		return;
	}

	// Initial state, or a machine that found a different number of reels than the server.
	if (SpinState.Slots.Num() == 0 || SpinState.Slots.Num() != ReelRuntime.Num())
	{
		if (SpinState.Slots.Num() != 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: server spun %d reels but this machine has %d, reels will not spin."),
				*GetNameSafe(GetOwner()), SpinState.Slots.Num(), ReelRuntime.Num());
		}
		return;
	}

	RolledSlots.Reset();
	RolledSymbols.Reset();
	for (int32 i = 0; i < SpinState.Slots.Num(); ++i)
	{
		const int32 Row = SpinState.Slots[i];
		const FSlotReelStrip* Strip = GetStrip(i);
		RolledSlots.Add(Row);
		RolledSymbols.Add(Strip && Strip->Symbols.IsValidIndex(Row) ? Strip->Symbols[Row] : ESlotSymbol::None);
	}
	Jackpot = USlotSymbolLibrary::GetJackpot(RolledSymbols);

	StartReelAnimation();
}

bool USlotMachineMechanic::ChooseMove(int32 OptionIndex)
{
	const TArray<int32> Options = GetMoveOptions();
	if (!bAwaitingChoice || !Options.IsValidIndex(OptionIndex))
	{
		return false;
	}

	bAwaitingChoice = false;
	HideChoicePrompt();

	const int32 MoveAmount = Options[OptionIndex];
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

TArray<int32> USlotMachineMechanic::GetMoveOptions() const
{
	if (Jackpot != ESlotJackpot::ThreeOfAKind)
	{
		return GetRolledValues();
	}

	// Three of a kind: the player picks any move in the jackpot range instead of a reel.
	TArray<int32> Options;
	const int32 MinMove = FMath::Max(1, JackpotMinMove);
	for (int32 Move = MinMove; Move <= FMath::Max(MinMove, JackpotMaxMove); ++Move)
	{
		Options.Add(Move);
	}
	return Options;
}

void USlotMachineMechanic::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bIsSpinning)
	{
		return;
	}

	Elapsed += DeltaTime;
	const int32 N = FMath::Max(1, SymbolsPerReel);
	bool bAllStopped = true;

	for (int32 i = 0; i < ReelRuntime.Num(); ++i)
	{
		FSlotReelRuntime& R = ReelRuntime[i];

		if (R.State == ESlotReelState::Spinning)
		{
			R.Position = FMath::Fmod(R.Position + R.Speed * DeltaTime, static_cast<float>(N));

			if (Elapsed >= SpinDuration + i * StopDelay)
			{
				// Scrolling down by one symbol moves the row above into the middle, so the rolled row
				// is in the middle at position (MiddleRowAtRest - row).
				const int32 Wanted = ((MiddleRowAtRest - RolledSlots[i]) % N + N) % N;

				// Downward distance from the current position to that symbol.
				float Ahead = FMath::Fmod(Wanted - R.Position, static_cast<float>(N));
				if (Ahead < 0.f)
				{
					Ahead += N;
				}
				if (Ahead < 2.f)
				{
					Ahead += N; // leave room to slow down
				}
				Ahead += N * ExtraLoopsWhenStopping;

				R.StartPosition = R.Position;
				R.TargetPosition = R.Position + Ahead;
				R.SettleElapsed = 0.f;
				// Ease-out with exponent 3 starts at 3*dist/T, so this keeps the speed continuous.
				R.SettleDuration = 3.f * Ahead / FMath::Max(1.f, R.Speed);
				R.State = ESlotReelState::Settling;
			}
		}
		else if (R.State == ESlotReelState::Settling)
		{
			R.SettleElapsed += DeltaTime;
			const float Alpha = FMath::Clamp(R.SettleElapsed / R.SettleDuration, 0.f, 1.f);
			R.Position = FMath::InterpEaseOut(R.StartPosition, R.TargetPosition, Alpha, 3.f);

			if (Alpha >= 1.f)
			{
				R.Position = FMath::Fmod(R.TargetPosition, static_cast<float>(N));
				R.State = ESlotReelState::Stopped;
				UGameSounds::Play(this, UGameSounds::Get().SlotReelStop);
			}
		}

		if (R.State != ESlotReelState::Stopped)
		{
			bAllStopped = false;
		}
		ApplyReelScroll(i);
	}

	if (bAllStopped)
	{
		FinishSpin();
	}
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

void USlotMachineMechanic::StopSpinSound()
{
	if (SpinSound)
	{
		SpinSound->Stop();
		SpinSound = nullptr;
	}
}

void USlotMachineMechanic::FinishSpin()
{
	bIsSpinning = false;
	SetComponentTickEnabled(false);
	StopSpinSound();

	if (Jackpot != ESlotJackpot::None)
	{
		UGameSounds::Play(this, UGameSounds::Get().Cheer);
		OnJackpot.Broadcast(Jackpot);
	}

	// Runs on every machine, so every player sees the banner, not only the one who spun.
	if (Jackpot == ESlotJackpot::ThreeOfAKind)
	{
		ShowJackpotBanner();
	}

	// On a player's machine the reels are only for show. The server offers the choice.
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}

	bAwaitingChoice = true;

	const TArray<int32> Values = GetRolledValues();
	FString ValuesText = FString::JoinBy(Values, TEXT(", "), [](int32 V) { return FString::FromInt(V); });
	if (Jackpot != ESlotJackpot::None)
	{
		ValuesText += FString::Printf(TEXT(" - JACKPOT: %s"), *UEnum::GetDisplayValueAsText(Jackpot).ToString());
	}

	UE_LOG(LogTemp, Log, TEXT("Slot machine rolled: %s"), *ValuesText);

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

	// One button per reel showing the symbol and its value, or one per move after three of a kind.
	const bool bFreeChoice = Jackpot == ESlotJackpot::ThreeOfAKind;
	const TArray<int32> Options = GetMoveOptions();
	TWeakObjectPtr<USlotMachineMechanic> WeakThis(this);
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		const FText Label = bFreeChoice
			? FText::AsNumber(Options[i])
			: FText::Format(LOCTEXT("ChoiceButton", "{0}\n{1}"),
				UEnum::GetDisplayValueAsText(RolledSymbols[i]), FText::AsNumber(Options[i]));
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
				.Text(Label)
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
				.Text(bFreeChoice
					? LOCTEXT("JackpotChoiceTitle", "JACKPOT! Choose how many tiles to move")
					: LOCTEXT("ChoiceTitle", "Choose how many tiles to move"))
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

void USlotMachineMechanic::ShowJackpotBanner()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport || JackpotBannerDuration <= 0.f)
	{
		return; // e.g. a dedicated server or a test world without a screen
	}
	HideJackpotBanner();

	// Near the top of the screen, so it doesn't cover the choice buttons. Clicks go through it.
	JackpotBanner = SNew(SBox)
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Top)
	.Padding(FMargin(0.f, 120.f, 0.f, 0.f))
	.Visibility(EVisibility::HitTestInvisible)
	[
		SNew(STextBlock)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 72))
		.ColorAndOpacity(FLinearColor(1.f, 0.8f, 0.1f))
		.ShadowOffset(FVector2D(4.f, 4.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
		.Text(LOCTEXT("JackpotBanner", "JACKPOT!"))
	];

	Viewport->AddViewportWidgetContent(JackpotBanner.ToSharedRef(), 101);
	World->GetTimerManager().SetTimer(JackpotBannerTimer, this, &USlotMachineMechanic::HideJackpotBanner, JackpotBannerDuration, false);
}

void USlotMachineMechanic::HideJackpotBanner()
{
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(JackpotBannerTimer);
	}

	if (!JackpotBanner.IsValid())
	{
		return;
	}

	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(JackpotBanner.ToSharedRef());
	}
	JackpotBanner.Reset();
}

#undef LOCTEXT_NAMESPACE