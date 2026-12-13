#include "ChaosCarnivalPlayerController.h"
#include "TurnSystem/TurnManager.h"
#include "Monsters/BoardMonster.h"
#include "Monsters/BoardMonsterManager.h"
#include "Minigames/MinigameManager.h"
#include "Minigames/SafeCracking/SafeCrackingPawn.h"
#include "Minigames/Rollercoaster/RollercoasterPlayerComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "UI/ChaosCarnivalHUD.h"
#include "UI/Panels/PathDecision/PathDecisionPanelWidget.h"
#include "UI/Panels/Action/SlotChoicePanelWidget.h"
#include "UI/Panels/PauseMenu/PauseMenuWidget.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/LightComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/Package.h"
#include "ShopTransactionComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemUseComponent.h"
#include "Items/ItemActionComponent.h"
#include "Items/ItemDefinition.h"

#define LOCTEXT_NAMESPACE "ChaosCarnivalPlayerController"

AChaosCarnivalPlayerController::AChaosCarnivalPlayerController()
{
	Shop = CreateDefaultSubobject<UShopTransactionComponent>(TEXT("ChaosShop"));
	Inventory = CreateDefaultSubobject<UInventoryComponent>(TEXT("ChaosInventory"));
	ItemUse = CreateDefaultSubobject<UItemUseComponent>(TEXT("ChaosItemUse"));
}

namespace
{
	/** Key of the on-screen debug message that lists the paths when there is no path decision panel. */
	constexpr int32 BoardPathDebugMessageKey = 9800;

	/** Key of the on-screen warning shown when a slot value must be picked but there is no slot choice panel. */
	constexpr int32 SlotChoiceDebugMessageKey = 9801;
}

#if !UE_BUILD_SHIPPING
void AChaosCarnivalPlayerController::OpenShopForTesting()
{
	if (Shop)
	{
		Shop->OpenShop();
	}
}
#endif

void AChaosCarnivalPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
#if !UE_BUILD_SHIPPING
	// Test shortcut that opens the shop anywhere. In the real game the shop only opens on a shop tile.
	InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ThisClass::OpenShopForTesting);
#endif
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ThisClass::TogglePauseMenu);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ThisClass::ToggleMapView);
	// Not consumed, so anything else listening to the wheel still gets it when the map is closed.
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ThisClass::ZoomMapIn).bConsumeInput = false;
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ThisClass::ZoomMapOut).bConsumeInput = false;
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ThisClass::StrikeBoardMonster);
	const FKey Keys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
		EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Keys); ++Index)
	{
		FInputKeyBinding Binding(FInputChord(Keys[Index]), IE_Pressed);
		Binding.bConsumeInput = false;
		Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &ThisClass::ChooseBoardPath, Index);
		InputComponent->KeyBindings.Add(MoveTemp(Binding));
	}
}

/**
 * @brief Works out which way each path goes as seen walking into the fork, stores the options and tells the UI.
 * Runs on the choosing player's own machine. The server sends the fork and the heading, not the camera: the board
 * camera keeps one angle all game, so its left and right differ from the pawn's.
 */
void AChaosCarnivalPlayerController::ClientOfferBoardPaths_Implementation(const TArray<FString>& Labels,
	const TArray<AActor*>& ChoiceTiles, const FVector& ForkLocation, const FVector& HeadingRight, int32 PlayerIndex, int32 RequestId)
{
	PendingPathRequestId = RequestId;
	PendingBoardPaths = FBoardPathDirections::MakeOptions(ForkLocation, HeadingRight, ChoiceTiles);

	// Keys 1-9 follow the server's order, so list the paths in that order.
	FString Message = FString::Printf(TEXT("Player %d: choose a path in your window or the server test window"), PlayerIndex + 1);
	for (int32 Index = 0; Index < ChoiceTiles.Num(); ++Index)
	{
		const FBoardPathOption* Option = PendingBoardPaths.FindByPredicate(
			[Index](const FBoardPathOption& Candidate) { return Candidate.ChoiceIndex == Index; });
		const FString DirectionLabel = Option ? Option->Label.ToString() : FString(TEXT("?"));
		const FString TileLabel = Labels.IsValidIndex(Index) ? Labels[Index] : FString(TEXT("?"));
		if (!IsValid(ChoiceTiles[Index]))
		{
			UE_LOG(LogTemp, Warning, TEXT("Board path %d (%s) did not resolve on this machine; it is sorted as if it were straight ahead."),
				Index + 1, *TileLabel);
		}
		Message += FString::Printf(TEXT("\nPress %d: %s (%s)"), Index + 1, *DirectionLabel, *TileLabel);
	}
	ClientMessage(Message);

	// The panel shows the choice with buttons; the debug text is only a fallback without one.
#if !UE_BUILD_SHIPPING
	if (GEngine && !HasPathDecisionPanel())
	{
		GEngine->AddOnScreenDebugMessage(BoardPathDebugMessageKey, 3600.f, FColor::Yellow, Message);
	}
#endif

	OnBoardPathsOffered.Broadcast(PendingBoardPaths);
}

void AChaosCarnivalPlayerController::StrikeBoardMonster()
{
	const auto* Game = GetWorld()->GetGameState<AChaosCarnivalGameState>();
	const auto* Board = Cast<ABoardMonsterManager>(UGameplayStatics::GetActorOfClass(this, ABoardMonsterManager::StaticClass()));
	if (!Game || !Board || Game->GetTurnPhase() != ETurnPhase::ItemChoice)
		return;
	for (ABoardMonster* Monster : Board->Monsters)
		if (IsValid(Monster) && Monster->IsA<AGallowgrin>())
		{
			ServerStrikeBoardMonster(Monster, Game->GetRoundNumber());
			return;
		}
}

void AChaosCarnivalPlayerController::ServerStrikeBoardMonster_Implementation(ABoardMonster* Expected, int32 Round)
{
	auto* Board = IsValid(Expected) ? Cast<ABoardMonsterManager>(Expected->GetOwner()) : nullptr;
	if (!Board || !Board->Monsters.Contains(Expected) || !Expected->IsA<AGallowgrin>() || Board->Strike(this, Expected, Round))
		return;
	// F strikes one eligible hunter, even when the first is out of reach or was already hit.
	for (ABoardMonster* Monster : Board->Monsters)
		if (Monster != Expected && Board->Strike(this, Monster, Round))
			return;
}

void AChaosCarnivalPlayerController::ChooseBoardPath(int32 ChoiceIndex)
{
	const bool bIsPendingPath = PendingBoardPaths.ContainsByPredicate(
		[ChoiceIndex](const FBoardPathOption& Option) { return Option.ChoiceIndex == ChoiceIndex; });
	if (!bIsPendingPath)
	{
		// Nothing offered, already chosen, or not one of the paths.
		return;
	}

	ServerChooseBoardPath(ChoiceIndex, PendingPathRequestId);

	// The server validates the choice and answers with ClientClearBoardPaths. Clearing now as well
	// means a second click or key press cannot send another choice.
	ClearPendingBoardPaths();
}

void AChaosCarnivalPlayerController::ClearPendingBoardPaths()
{
	const bool bWasPending = HasPendingBoardPaths();
	PendingBoardPaths.Reset();

	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(BoardPathDebugMessageKey);
	}

	// Only when something changed, so the server's clear after a local choice does not fire twice.
	if (bWasPending)
	{
		OnBoardPathsCleared.Broadcast();

		// The choice is made, so the map closes unless the phase still allows it.
		CloseMapIfNotAllowed();
	}
}

bool AChaosCarnivalPlayerController::HasPathDecisionPanel() const
{
	const AChaosCarnivalHUD* ChaosHUD = Cast<AChaosCarnivalHUD>(GetHUD());
	return ChaosHUD && ChaosHUD->GetPanel<UPathDecisionPanelWidget>() != nullptr;
}

void AChaosCarnivalPlayerController::ServerChooseBoardPath_Implementation(int32 ChoiceIndex, int32 RequestId)
{
	if (ATurnManager* Manager = FindTurnManager())
	{
		Manager->ChooseBoardPath(this, ChoiceIndex, RequestId);
	}
}

void AChaosCarnivalPlayerController::ClientClearBoardPaths_Implementation()
{
	ClearPendingBoardPaths();
}

ATurnManager* AChaosCarnivalPlayerController::FindTurnManager() const
{
	return Cast<ATurnManager>(UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass()));
}

int32 AChaosCarnivalPlayerController::GetServerBoardPlayerIndex() const
{
	const AChaosCarnivalPlayerState* ChaosPlayerState = GetPlayerState<AChaosCarnivalPlayerState>();
	return ChaosPlayerState ? ChaosPlayerState->BoardPlayerIndex : INDEX_NONE;
}

void AChaosCarnivalPlayerController::RequestSkipItem()
{
	ServerRequestSkipItem();
}

void AChaosCarnivalPlayerController::RequestSpin()
{
	ServerRequestSpin();
}

void AChaosCarnivalPlayerController::RequestReadyForMinigame()
{
	ServerRequestReadyForMinigame();
}

void AChaosCarnivalPlayerController::ServerRequestReadyForMinigame_Implementation()
{
	AMinigameManager* Manager = Cast<AMinigameManager>(
		UGameplayStatics::GetActorOfClass(this, AMinigameManager::StaticClass())
	);

	// SetPlayerReady ignores it if there is no ready-up right now.
	if (Manager)
	{
		Manager->SetPlayerReady(GetPlayerState<AChaosCarnivalPlayerState>());
	}
}

/**
 * @brief Where this player sees from. The server also uses it to pick what to send them.
 * For a remote player, the server only hears where their own pawn or spectator camera is. While the server has them
 * watch another player's pawn, for example in a minigame they are not in, it sees them at that pawn instead.
 * Otherwise the minigame they watch would stay empty: it is loaded far away from the board.
 */
void AChaosCarnivalPlayerController::GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const
{
	Super::GetPlayerViewPoint(Location, Rotation);

	if (!HasAuthority() || IsLocalController())
	{
		return;
	}

	const APawn* Watched = Cast<APawn>(GetViewTarget());
	if (Watched && Watched != GetPawn())
	{
		Location = Watched->GetActorLocation();
		Rotation = Watched->GetActorRotation();
	}
}

void AChaosCarnivalPlayerController::ServerRequestSkipItem_Implementation()
{
	ATurnManager* Manager = FindTurnManager();
	const int32 PlayerIndex = GetServerBoardPlayerIndex();
	// SkipItem checks that this is the active player and the item-choice phase.
	if (!Manager || PlayerIndex == INDEX_NONE || !Manager->SkipItem(PlayerIndex))
	{
		UE_LOG(LogTemp, Verbose, TEXT("%s: skip item request rejected (board player %d, TurnManager %s)."),
			*GetName(), PlayerIndex + 1, Manager ? TEXT("found") : TEXT("missing"));
	}
}

void AChaosCarnivalPlayerController::RequestUseItem(UItemDefinition* Item, AActor* Target)
{
	ServerRequestUseItem(Item, Target);
}

void AChaosCarnivalPlayerController::ServerRequestUseItem_Implementation(UItemDefinition* Item, AActor* Target)
{
	ATurnManager* Manager = FindTurnManager();
	const int32 PlayerIndex = GetServerBoardPlayerIndex();
	// UseInventoryItem checks the turn, the phase, the item and the target.
	if (!Manager || PlayerIndex == INDEX_NONE || !Manager->UseInventoryItem(PlayerIndex, Item, Target))
	{
		UE_LOG(LogTemp, Verbose, TEXT("%s: use item request rejected (board player %d, TurnManager %s)."),
			*GetName(), PlayerIndex + 1, Manager ? TEXT("found") : TEXT("missing"));
	}
}

void AChaosCarnivalPlayerController::ServerRequestSpin_Implementation()
{
	ATurnManager* Manager = FindTurnManager();
	const int32 PlayerIndex = GetServerBoardPlayerIndex();
	// ActivateSlot checks that this is the active player and the ready-for-slot phase.
	if (!Manager || PlayerIndex == INDEX_NONE || !Manager->ActivateSlot(PlayerIndex))
	{
		UE_LOG(LogTemp, Verbose, TEXT("%s: spin request rejected (board player %d, TurnManager %s)."),
			*GetName(), PlayerIndex + 1, Manager ? TEXT("found") : TEXT("missing"));
	}
}

/**
 * @brief Stores the rolled values and tells the UI. Runs on the active player's own machine.
 */
void AChaosCarnivalPlayerController::ClientOfferSlotChoices_Implementation(const TArray<FSlotChoiceOption>& Options, int32 RequestId)
{
	PendingSlotRequestId = RequestId;
	PendingSlotChoices = Options;

	const FString ValuesText = FString::JoinBy(Options, TEXT(", "), [](const FSlotChoiceOption& Option)
	{
		return FString::Printf(TEXT("%s %d"), *Option.SymbolName.ToString(), Option.Value);
	});
	UE_LOG(LogTemp, Log, TEXT("%s: choose a slot value: %s"), *GetName(), *ValuesText);

	// Without the panel this player has no way to choose (the slot machine's own prompt is off).
	const AChaosCarnivalHUD* ChaosHUD = Cast<AChaosCarnivalHUD>(GetHUD());
	if (GetHUD() && !(ChaosHUD && ChaosHUD->GetPanel<USlotChoicePanelWidget>()))
	{
		const FString Warning = FString::Printf(
			TEXT("No Slot Choice panel to pick a value (%s). Set Slot Choice Panel Class in Project Settings > Chaos Carnival, ")
			TEXT("or untick Use Umg Slot Choice on the TurnManager."), *ValuesText);
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Warning);
#if !UE_BUILD_SHIPPING
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(SlotChoiceDebugMessageKey, 3600.f, FColor::Orange, Warning);
		}
#endif
	}

	OnSlotChoicesOffered.Broadcast(PendingSlotChoices);
}

void AChaosCarnivalPlayerController::ClientClearSlotChoices_Implementation()
{
	ClearPendingSlotChoices();
}

void AChaosCarnivalPlayerController::ClientShowSabotageMessage_Implementation(APlayerState* By, APlayerState* To, const FText& Message, bool bMonsterMessage)
{
	if (AChaosCarnivalHUD* CarnivalHud = GetHUD<AChaosCarnivalHUD>())
	{
		CarnivalHud->ShowSabotageMessage(By, To, Message, bMonsterMessage);
	}
}

void AChaosCarnivalPlayerController::ClientPlayItemUse_Implementation(APlayerState* User, const UItemDefinition* Item,
	APlayerState* Target)
{
	UItemActionComponent* Action = UItemActionComponent::FindOrAdd(User ? User->GetPawn() : nullptr);
	if (Action && Item)
	{
		Action->PlayUse(*Item, Target ? Target->GetPawn() : nullptr);
	}
}

void AChaosCarnivalPlayerController::ClientPlayItemHit_Implementation(APlayerState* Victim, const UItemDefinition* Item,
	int32 Amount, bool bBlocked)
{
	UItemActionComponent* Action = UItemActionComponent::FindOrAdd(Victim ? Victim->GetPawn() : nullptr);
	if (Action)
	{
		Action->PlayHit(Item, Amount, bBlocked);
	}
}

void AChaosCarnivalPlayerController::ServerChooseSlotValue_Implementation(int32 ReelIndex, int32 RequestId)
{
	if (ATurnManager* Manager = FindTurnManager())
	{
		Manager->ChooseSlotValue(this, ReelIndex, RequestId);
	}
}

void AChaosCarnivalPlayerController::ServerReportScreamLoudness_Implementation(float Loudness)
{
	// A report that was on its way when the minigame ended finds no component, and is dropped.
	if (URollercoasterPlayerComponent* Coaster = FindComponentByClass<URollercoasterPlayerComponent>())
	{
		Coaster->ReceiveLoudness(Loudness);
	}
}

void AChaosCarnivalPlayerController::ChooseSlotValue(int32 ReelIndex)
{
	const bool bIsPendingValue = PendingSlotChoices.ContainsByPredicate(
		[ReelIndex](const FSlotChoiceOption& Option) { return Option.ReelIndex == ReelIndex; });
	if (!bIsPendingValue)
	{
		// Nothing offered, already chosen, or not one of the reels.
		return;
	}

	ServerChooseSlotValue(ReelIndex, PendingSlotRequestId);

	// The server answers with ClientClearSlotChoices. Clearing now as well means a second click cannot send again.
	ClearPendingSlotChoices();
}

void AChaosCarnivalPlayerController::ClearPendingSlotChoices()
{
	const bool bWasPending = HasPendingSlotChoices();
	PendingSlotChoices.Reset();

	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(SlotChoiceDebugMessageKey);
	}

	// Only when something changed, so the server's clear after a local choice does not fire twice.
	if (bWasPending)
	{
		OnSlotChoicesCleared.Broadcast();

		// The choice is made, so the map closes unless the phase still allows it.
		CloseMapIfNotAllowed();
	}
}

void AChaosCarnivalPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideSwapPrompt();
	Shop->CloseShop();
	if (HasPendingBoardPaths())
	{
		ClearPendingBoardPaths();
	}
	if (HasPendingSlotChoices())
	{
		ClearPendingSlotChoices();
	}
	UIInputRequesters.Reset();
	bUIInputModeActive = false;
	if (AChaosCarnivalGameState* GameState = MapViewGameState.Get())
	{
		GameState->OnTurnStateChanged.RemoveDynamic(this, &ThisClass::HandleTurnStateChangedForMap);
	}
	Super::EndPlay(EndPlayReason);
}

void AChaosCarnivalPlayerController::AddUIInputRequest(UObject* Requester)
{
	if (!IsLocalController() || !IsValid(Requester))
	{
		return;
	}

	RemoveStaleUIInputRequests();
	UIInputRequesters.Add(Requester);

	// Applied on every request, not only the first, so a panel opened after something else
	// switched back to Game Only (e.g. the slot machine prompt) still gets the cursor.
	ApplyUIInputMode(true);
}

void AChaosCarnivalPlayerController::RemoveUIInputRequest(UObject* Requester)
{
	if (!IsLocalController())
	{
		return;
	}

	UIInputRequesters.Remove(Requester);
	RemoveStaleUIInputRequests();

	// Only undo the input mode this controller set, so removing a request that was never made
	// does not take the cursor away from someone else.
	if (UIInputRequesters.IsEmpty() && bUIInputModeActive)
	{
		ApplyUIInputMode(false);
	}
}

bool AChaosCarnivalPlayerController::HasUIInputRequests() const
{
	for (const TWeakObjectPtr<UObject>& Requester : UIInputRequesters)
	{
		if (Requester.IsValid())
		{
			return true;
		}
	}
	return false;
}

void AChaosCarnivalPlayerController::RefreshUIInputMode()
{
	if (!IsLocalController())
	{
		return;
	}

	RemoveStaleUIInputRequests();
	ApplyUIInputMode(HasUIInputRequests());
}

void AChaosCarnivalPlayerController::TogglePauseMenu()
{
	if (const auto* SafePawn = Cast<ASafeCrackingPawn>(GetPawn()); SafePawn && SafePawn->BlocksPause()) return;
	if (!IsLocalController())
	{
		return;
	}

	// Esc closes the shop first. It normally handles Esc itself, but a HUD panel opening on top of it takes away its focus.
	if (Shop->IsShopOpen())
	{
		Shop->CloseShop();
		return;
	}

	const AChaosCarnivalHUD* ChaosHUD = Cast<AChaosCarnivalHUD>(GetHUD());
	UPauseMenuWidget* PauseMenu = ChaosHUD ? ChaosHUD->GetPanel<UPauseMenuWidget>() : nullptr;
	if (!PauseMenu)
	{
		static bool bWarnedNoPauseMenu = false;
		if (!bWarnedNoPauseMenu)
		{
			bWarnedNoPauseMenu = true;
			UE_LOG(LogTemp, Warning, TEXT("%s: Esc pressed but there is no pause menu. ")
				TEXT("Set Pause Menu Panel Class in Project Settings > Game > Chaos Carnival > HUD | Panels."), *GetName());
		}
		return;
	}

	// Closing always works; opening only during a match, never in the main menu or lobby.
	if (!PauseMenu->IsPanelShown() && IsInMenuLevel())
	{
		return;
	}

	PauseMenu->TogglePauseMenu();
}

void AChaosCarnivalPlayerController::ToggleMapView()
{
	if (!IsLocalController())
	{
		return;
	}

	if (bShowingMap)
	{
		CloseMapView();
		return;
	}

	UWorld* World = GetWorld();
	AChaosCarnivalGameState* GameState = World ? World->GetGameState<AChaosCarnivalGameState>() : nullptr;
	if (!GameState || !CanShowMap(GameState->GetTurnPhase()))
	{
		return;
	}

	TArray<AActor*> MapCameras;
	UGameplayStatics::GetAllActorsWithTag(this, MapCameraTag, MapCameras);
	if (MapCameras.IsEmpty())
	{
		static bool bWarnedNoMapCamera = false;
		if (!bWarnedNoMapCamera)
		{
			bWarnedNoMapCamera = true;
			UE_LOG(LogTemp, Warning, TEXT("%s: M pressed but no actor has the tag %s. ")
				TEXT("Place a camera above the board and give it that tag."), *GetName(), *MapCameraTag.ToString());
		}
		return;
	}

	PrepareMapZoom(MapCameras[0]);

	// Remembered so M goes back to the same view, e.g. the slot machine camera rather than the pawn.
	ViewTargetBeforeMap = GetViewTarget();
	SetViewTargetWithBlend(MapCameras[0], MapViewBlendTime, VTBlend_EaseInOut, 2.f);
	bShowingMap = true;
	OnMapViewChanged.Broadcast();
	SetMapLightsOn(true);

	AddUIInputRequest(MapCameras[0]);

	// Only listened to while the map is shown, so it closes when the phase moves on.
	MapViewGameState = GameState;
	GameState->OnTurnStateChanged.AddUniqueDynamic(this, &ThisClass::HandleTurnStateChangedForMap);
}

void AChaosCarnivalPlayerController::CloseMapView()
{
	bShowingMap = false;
	OnMapViewChanged.Broadcast();
	SetMapLightsOn(false);
	RestoreMapLightIntensities();
	RemoveUIInputRequest(ZoomedMapCamera.Get());

	// Glides back while the view blends away, so the map opens zoomed out next time.
	MapCameraZoomTarget = MapCameraHomeLocation;

	if (AChaosCarnivalGameState* GameState = MapViewGameState.Get())
	{
		GameState->OnTurnStateChanged.RemoveDynamic(this, &ThisClass::HandleTurnStateChangedForMap);
	}
	MapViewGameState.Reset();

	AActor* PreviousView = ViewTargetBeforeMap.Get();
	ViewTargetBeforeMap.Reset();
	if (AActor* BackTo = PreviousView ? PreviousView : GetPawn())
	{
		SetViewTargetWithBlend(BackTo, MapViewBlendTime, VTBlend_EaseInOut, 2.f);
	}
}

bool AChaosCarnivalPlayerController::CanShowMapInPhase(ETurnPhase Phase)
{
	return Phase == ETurnPhase::ItemChoice || Phase == ETurnPhase::ReadyForSlot;
}

bool AChaosCarnivalPlayerController::CanShowMap(ETurnPhase Phase) const
{
	// A fork or slot value is offered during movement and the spin, so it opens the map on its own.
	return CanShowMapInPhase(Phase) || HasPendingBoardPaths() || HasPendingSlotChoices();
}

void AChaosCarnivalPlayerController::CloseMapIfNotAllowed()
{
	if (!bShowingMap)
	{
		return;
	}

	const AChaosCarnivalGameState* GameState = MapViewGameState.Get();
	if (!GameState || !CanShowMap(GameState->GetTurnPhase()))
	{
		CloseMapView();
	}
}

void AChaosCarnivalPlayerController::HandleTurnStateChangedForMap(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	if (bShowingMap && !CanShowMap(Phase))
	{
		CloseMapView();
	}
}

int32 AChaosCarnivalPlayerController::GetTilesToNextShop() const
{
	const AChaosCarnivalPlayerState* ChaosPlayerState = GetPlayerState<AChaosCarnivalPlayerState>();
	AActor* Tile = ChaosPlayerState ? ChaosPlayerState->CurrentTile.Get() : nullptr;
	if (!IsValid(Tile))
	{
		return INDEX_NONE;
	}

	if (TilesToNextShopFrom.Get() == Tile)
	{
		return CachedTilesToNextShop;
	}

	// Not cached without a manager: on a client the level may still be loading it.
	const ATurnManager* TurnManager = FindTurnManager();
	if (!TurnManager)
	{
		return INDEX_NONE;
	}

	CachedTilesToNextShop = FBoardTileLinks::GetStepsToNextTileWithTag(Tile, TurnManager->GetShopTileTag());
	TilesToNextShopFrom = Tile;
	return CachedTilesToNextShop;
}

FText AChaosCarnivalPlayerController::GetTilesToNextShopText() const
{
	const AChaosCarnivalPlayerState* ChaosPlayerState = GetPlayerState<AChaosCarnivalPlayerState>();
	if (!ChaosPlayerState || !IsValid(ChaosPlayerState->CurrentTile.Get()))
	{
		return FText::GetEmpty();
	}

	const int32 Tiles = GetTilesToNextShop();
	if (Tiles == INDEX_NONE)
	{
		return LOCTEXT("NoShopAhead", "No shop ahead");
	}
	return FText::Format(LOCTEXT("TilesToNextShop", "Next shop: {0} {0}|plural(one=tile,other=tiles)"), Tiles);
}

void AChaosCarnivalPlayerController::SetMapLightsOn(bool bOn)
{
	TArray<AActor*> MapLights;
	UGameplayStatics::GetAllActorsWithTag(this, MapLightTag, MapLights);

	// Lights only change how this machine draws the board, so other players are not affected.
	for (AActor* MapLight : MapLights)
	{
		TInlineComponentArray<ULightComponent*> Lights(MapLight);
		for (ULightComponent* Light : Lights)
		{
			Light->SetVisibility(bOn);
			if (bOn && !MapLightBaseIntensities.Contains(Light))
			{
				MapLightBaseIntensities.Add(Light, Light->Intensity);
			}
		}
	}
}

namespace
{
	/** How far the map zoom looks for the board below the map camera. */
	constexpr float MapZoomTraceLength = 100000.f;

	/** Board distance used when the trace finds nothing, e.g. the board has no collision. */
	constexpr float MapZoomFallbackBoardDistance = 3000.f;

	/** @brief The direction the map camera looks: its camera component if it has one, otherwise the actor. */
	FVector GetMapCameraForward(const AActor* Camera)
	{
		const UCameraComponent* CameraComponent = Camera->FindComponentByClass<UCameraComponent>();
		return CameraComponent ? CameraComponent->GetForwardVector() : Camera->GetActorForwardVector();
	}
}

void AChaosCarnivalPlayerController::PrepareMapZoom(AActor* Camera)
{
	// Same camera as before: keep the home, since it may still be gliding back from the last zoom.
	if (ZoomedMapCamera.Get() == Camera)
	{
		return;
	}

	ZoomedMapCamera = Camera;
	MapCameraHomeLocation = Camera->GetActorLocation();
	MapCameraZoomTarget = MapCameraHomeLocation;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MapZoomTrace), false, Camera);
	Params.AddIgnoredActor(GetPawn());
	FHitResult Hit;
	const FVector End = MapCameraHomeLocation + GetMapCameraForward(Camera) * MapZoomTraceLength;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, MapCameraHomeLocation, End, ECC_Visibility, Params);
	MapCameraBoardDistance = bHit ? Hit.Distance : MapZoomFallbackBoardDistance;
}

void AChaosCarnivalPlayerController::ZoomMapIn()
{
	StepMapZoom(true);
}

void AChaosCarnivalPlayerController::ZoomMapOut()
{
	StepMapZoom(false);
}

void AChaosCarnivalPlayerController::StepMapZoom(bool bZoomIn)
{
	AActor* Camera = ZoomedMapCamera.Get();
	if (!bShowingMap || !Camera)
	{
		return;
	}

	// Depth is how far the target is in front of home along the view, so it is the same wherever the cursor was.
	const FVector Forward = GetMapCameraForward(Camera);
	const FVector Offset = MapCameraZoomTarget - MapCameraHomeLocation;
	const float Depth = FVector::DotProduct(Offset, Forward);
	const float MaxDepth = MapCameraBoardDistance * MapMaxZoom;
	const float Step = MaxDepth / MapZoomSteps;

	if (bZoomIn)
	{
		const float NewDepth = FMath::Min(Depth + Step, MaxDepth);
		if (NewDepth <= Depth)
		{
			return;
		}

		// Moving along the ray under the cursor keeps that spot under the cursor. Without a cursor, zoom to the middle.
		FVector RayOrigin;
		FVector Direction;
		if (!DeprojectMousePositionToWorld(RayOrigin, Direction) || FVector::DotProduct(Direction, Forward) < 0.1f)
		{
			Direction = Forward;
		}
		MapCameraZoomTarget += Direction * ((NewDepth - Depth) / FVector::DotProduct(Direction, Forward));
	}
	else
	{
		// Shrinks the offset towards home rather than moving along the cursor, so zooming fully out always ends at home.
		const float NewDepth = FMath::Max(Depth - Step, 0.f);
		MapCameraZoomTarget = Depth > KINDA_SMALL_NUMBER
			? MapCameraHomeLocation + Offset * (NewDepth / Depth)
			: MapCameraHomeLocation;
	}
}

void AChaosCarnivalPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	AActor* Camera = ZoomedMapCamera.Get();
	if (!Camera)
	{
		return;
	}

	const FVector Location = Camera->GetActorLocation();
	if (!Location.Equals(MapCameraZoomTarget, 0.1f))
	{
		Camera->SetActorLocation(MapZoomSpeed > 0.f
			? FMath::VInterpTo(Location, MapCameraZoomTarget, DeltaTime, MapZoomSpeed)
			: MapCameraZoomTarget);
	}

	if (bShowingMap)
	{
		UpdateMapLightsForZoom();
	}
}

void AChaosCarnivalPlayerController::UpdateMapLightsForZoom()
{
	const AActor* Camera = ZoomedMapCamera.Get();
	if (!Camera || MapCameraBoardDistance <= 0.f)
	{
		return;
	}

	// Uses where the camera is now, not the target, so the light follows the glide.
	const float Depth = FVector::DotProduct(Camera->GetActorLocation() - MapCameraHomeLocation, GetMapCameraForward(Camera));
	const float Zoom = FMath::Clamp(Depth / MapCameraBoardDistance, 0.f, 0.95f);
	const float Scale = FMath::Pow(1.f - Zoom, 3.f);

	for (const TPair<TWeakObjectPtr<ULightComponent>, float>& Entry : MapLightBaseIntensities)
	{
		ULightComponent* Light = Entry.Key.Get();
		const float Intensity = Entry.Value * Scale;
		if (Light && !FMath::IsNearlyEqual(Light->Intensity, Intensity))
		{
			Light->SetIntensity(Intensity);
		}
	}
}

void AChaosCarnivalPlayerController::RestoreMapLightIntensities()
{
	for (const TPair<TWeakObjectPtr<ULightComponent>, float>& Entry : MapLightBaseIntensities)
	{
		if (ULightComponent* Light = Entry.Key.Get())
		{
			Light->SetIntensity(Entry.Value);
		}
	}
}

bool AChaosCarnivalPlayerController::IsInMenuLevel() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	// In Play-In-Editor the level is renamed (UEDPIE_0_MainMenuMap), so strip that first.
	const FString LevelPackage = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	const UChaosCarnivalSettings* Settings = GetDefault<UChaosCarnivalSettings>();
	for (const TSoftObjectPtr<UWorld>& MenuMap : {Settings->MainMenuMap, Settings->LobbyMap})
	{
		if (!MenuMap.IsNull() && MenuMap.ToSoftObjectPath().GetLongPackageName() == LevelPackage)
		{
			return true;
		}
	}
	return false;
}

void AChaosCarnivalPlayerController::RemoveStaleUIInputRequests()
{
	for (auto It = UIInputRequesters.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

void AChaosCarnivalPlayerController::ApplyUIInputMode(bool bUIInput)
{
	if (bUIInput)
	{
		// No widget gets focus, so the game viewport keeps the keyboard and key bindings keep working.
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		SetInputMode(InputMode);
		SetShowMouseCursor(true);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}

	bUIInputModeActive = bUIInput;
}

#undef LOCTEXT_NAMESPACE
