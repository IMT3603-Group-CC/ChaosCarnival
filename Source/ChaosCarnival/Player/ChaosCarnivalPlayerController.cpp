#include "ChaosCarnivalPlayerController.h"
#include "TurnSystem/TurnManager.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"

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

void AChaosCarnivalPlayerController::ClientOfferBoardPaths_Implementation(
	const TArray<FString>& Labels, int32 PlayerIndex, int32 RequestId)
{
	PendingPathCount = Labels.Num();
	PendingPathRequestId = RequestId;
	FString Message = FString::Printf(TEXT("Player %d: choose a path in your window or the server test window"), PlayerIndex + 1);
	for (int32 Index = 0; Index < Labels.Num(); ++Index)
	{
		Message += FString::Printf(TEXT("\nPress %d: %s"), Index + 1, *Labels[Index]);
	}
	ClientMessage(Message);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9800, 3600.f, FColor::Yellow, Message);
	}
}

void AChaosCarnivalPlayerController::ChooseBoardPath(int32 ChoiceIndex)
{
	if (ChoiceIndex >= 0 && ChoiceIndex < PendingPathCount)
	{
		ServerChooseBoardPath(ChoiceIndex, PendingPathRequestId);
	}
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
	PendingPathCount = 0;
	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(9800);
	}
}

void AChaosCarnivalPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PendingPathCount > 0)
	{
		ClientClearBoardPaths_Implementation();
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
