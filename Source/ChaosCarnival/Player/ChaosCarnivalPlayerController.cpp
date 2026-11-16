#include "ChaosCarnivalPlayerController.h"
#include "TurnSystem/TurnManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "UI/ChaosCarnivalHUD.h"
#include "UI/Panels/PathDecision/PathDecisionPanelWidget.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	/** Key of the on-screen debug message that lists the paths when there is no path decision panel. */
	constexpr int32 BoardPathDebugMessageKey = 9800;
}

void AChaosCarnivalPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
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
 * @brief Works out which way each path goes as seen from this player's camera, stores the options
 * and tells the UI. Runs on the choosing player's own machine.
 */
void AChaosCarnivalPlayerController::ClientOfferBoardPaths_Implementation(
	const TArray<FString>& Labels, const TArray<AActor*>& ChoiceTiles, int32 PlayerIndex, int32 RequestId)
{
	PendingPathRequestId = RequestId;
	PendingBoardPaths = FBoardPathDirections::MakeOptions(GetBoardPathOrigin(), GetBoardPathViewRight(), ChoiceTiles);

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
	if (GEngine && !HasPathDecisionPanel())
	{
		GEngine->AddOnScreenDebugMessage(BoardPathDebugMessageKey, 3600.f, FColor::Yellow, Message);
	}

	OnBoardPathsOffered.Broadcast(PendingBoardPaths);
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
	}
}

FVector AChaosCarnivalPlayerController::GetBoardPathOrigin() const
{
	if (const APawn* BoardPawn = GetPawn())
	{
		return BoardPawn->GetActorLocation();
	}

	const AChaosCarnivalPlayerState* ChaosPlayerState = GetPlayerState<AChaosCarnivalPlayerState>();
	if (ChaosPlayerState && IsValid(ChaosPlayerState->CurrentTile))
	{
		return ChaosPlayerState->CurrentTile->GetActorLocation();
	}

	UE_LOG(LogTemp, Warning, TEXT("%s: no pawn or current tile to measure board paths from."), *GetName());
	return FVector::ZeroVector;
}

FVector AChaosCarnivalPlayerController::GetBoardPathViewRight() const
{
	// The camera manager knows the camera the player actually sees, including a level camera set as view target.
	const FRotator ViewRotation = PlayerCameraManager ? PlayerCameraManager->GetCameraRotation() : GetControlRotation();
	return ViewRotation.RotateVector(FVector::RightVector);
}

bool AChaosCarnivalPlayerController::HasPathDecisionPanel() const
{
	const AChaosCarnivalHUD* ChaosHUD = Cast<AChaosCarnivalHUD>(GetHUD());
	return ChaosHUD && ChaosHUD->GetPanel<UPathDecisionPanelWidget>() != nullptr;
}

void AChaosCarnivalPlayerController::ServerChooseBoardPath_Implementation(int32 ChoiceIndex, int32 RequestId)
{
	if (ATurnManager* Manager = Cast<ATurnManager>(UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass())))
	{
		Manager->ChooseBoardPath(this, ChoiceIndex, RequestId);
	}
}

void AChaosCarnivalPlayerController::ClientClearBoardPaths_Implementation()
{
	ClearPendingBoardPaths();
}

void AChaosCarnivalPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasPendingBoardPaths())
	{
		ClearPendingBoardPaths();
	}
	UIInputRequesters.Reset();
	bUIInputModeActive = false;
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
