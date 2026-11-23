#include "TurnManager.h"
#include "Movement/SlotMachine/slotMachineMechanic.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "TurnSystem/SlotChoiceTypes.h"

/**
 * Activates the slot amchine for the active player
 * 
 * @param PlayerIndex The index of the player activating the slot machine
 * @return True if the slot machine was activated successfully
 */
bool ATurnManager::ActivateSlot(int32 PlayerIndex)
{
	if (GetNetMode() == NM_Client) return false;
	//Check if the player is active
	if (!IsActivePlayer(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot activation rejected: Player %d is not active."),
			PlayerIndex + 1
		);

		return false;
	}

	// Check if the current phase is ready for slot
	if (CurrentPhase != ETurnPhase::ReadyForSlot)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot activation rejected: Not in the ready-for-slot phase.")
		);

		return false;
	}

	// Spin the real slot machine if one is connected. Without one, the result comes from OnSlotResult (e.g. the key tester).
	if (SlotMachine && !SlotMachine->Spin())
	{
		UE_LOG(LogTemp, Warning, TEXT("Slot activation rejected: the slot machine could not spin."));
		return false;
	}

	SetPhase(ETurnPhase::WaitingForSlotResult);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d activated the slot machine. Waiting for slot result."),
		PlayerIndex + 1
	);

	// Notify any listeners that the slot machine has been activated.
	OnSlotRequested.Broadcast(PlayerIndex);
	
	return true;
}

/**
 * Called when the slot machine returns a result.
 * @param Steps The number of steps the player will move.
 */
void ATurnManager::OnSlotResult(int32 Steps) 
{
	if (GetNetMode() == NM_Client) return;
	// Check if the current phase is waiting for slot result
	if (CurrentPhase != ETurnPhase::WaitingForSlotResult)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot result rejected: Not in the waiting-for-slot-result phase.")
		);

		return;
	}
	
	// Check if the number of steps is valid
	if (Steps <= 0)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Slot result rejected: Invalid number of steps (%d)."),
			Steps
		);

		return;
	}

	// Rocket Skates add their steps to whatever was rolled.
	if (TurnBonusSteps > 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Player %d gets %d extra steps."), ActivePlayerIndex + 1, TurnBonusSteps);
		Steps += TurnBonusSteps;
		TurnBonusSteps = 0;
	}

	PendingMovementSteps = Steps;
	
	// Update the current phase to moving
	SetPhase(ETurnPhase::Moving);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d will move %d steps. Waiting for movement to finish."),
		ActivePlayerIndex + 1,
		Steps
	);
	
	// Listeners observe the request; C++ movement owns completion.
	OnMoveRequested.Broadcast(ActivePlayerIndex, Steps);
	if (!MoveActivePlayerAlongBoard(Steps))
	{
		UE_LOG(LogTemp, Error, TEXT("Board movement failed for player %d; check its pawn and CurrentTile."), ActivePlayerIndex + 1);
		PendingMovementSteps = 0;
		SetPhase(ETurnPhase::ReadyForSlot);
	}
}

/**
 * Handles the choice of a move amount.
 * @param MoveAmount The number of steps the player will move.
 */
void ATurnManager::HandleMoveChosen(int32 MoveAmount)
{
	// Whoever chose (the player's panel, the key tester or the built-in prompt), the offer is over.
	ClearSlotChoiceOffer();
	if (bUseUmgSlotChoice && SlotMachine)
	{
		// Undo the built-in prompt HandleSpinFinished may have turned on for one spin.
		SlotMachine->SetShowChoicePrompt(false);
	}

	if (bDiscardingSlotChoice)
	{
		return;
	}
	OnSlotResult(MoveAmount);
}

/**
 * Called when the slot machine's reels stop. Offers the rolled values to the active player's own UI.
 * @param Values The move amount of each reel, left to right.
 */
void ATurnManager::HandleSpinFinished(const TArray<int32>& Values)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || !SlotMachine)
	{
		return;
	}

	// The turn that spun ended while the reels were turning (e.g. the player was eliminated), so nobody may choose.
	if (CurrentPhase != ETurnPhase::WaitingForSlotResult)
	{
		CancelSlotChoice();
		return;
	}

	// Four of a kind: the spinning player gets Joker Cards, then picks a value as usual.
	if (SlotMachine->GetJackpot() == ESlotJackpot::FourOfAKind)
	{
		const AChaosCarnivalPlayerState* PlayerState = GetBoardPlayerState(ActivePlayerIndex);
		UJokerCardComponent* JokerCards = PlayerState ? PlayerState->GetJokerCardComponent() : nullptr;
		if (JokerCards && SlotMachine->GetJackpotJokerCards() > 0)
		{
			JokerCards->AddJokerCards(SlotMachine->GetJackpotJokerCards());
			UE_LOG(LogTemp, Log, TEXT("Board player %d hit four of a kind and got %d Joker Cards."),
				ActivePlayerIndex + 1, SlotMachine->GetJackpotJokerCards());
		}
		else if (!JokerCards)
		{
			UE_LOG(LogTemp, Warning, TEXT("TurnManager: player %d hit four of a kind but has no JokerCardComponent."),
				ActivePlayerIndex + 1);
		}
	}

	if (!bUseUmgSlotChoice)
	{
		return;
	}

	APlayerController* PC = RegisteredPlayers.IsValidIndex(ActivePlayerIndex) ? RegisteredPlayers[ActivePlayerIndex].Get() : nullptr;
	AChaosCarnivalPlayerController* BoardPC = Cast<AChaosCarnivalPlayerController>(PC);
	if (!BoardPC)
	{
		// Without our controller there is no panel to offer to. The slot machine opens its prompt right after this.
		UE_LOG(LogTemp, Error,
			TEXT("TurnManager: player %d has no ChaosCarnivalPlayerController; using the slot machine's built-in prompt on the server for this spin."),
			ActivePlayerIndex + 1);
		SlotMachine->SetShowChoicePrompt(true);
		return;
	}

	// Three of a kind: the player picks any move in the jackpot range instead of a reel's value.
	TArray<FSlotChoiceOption> Options = SlotMachine->GetJackpot() == ESlotJackpot::ThreeOfAKind
		? FSlotChoiceOptions::MakeJackpotOptions(SlotMachine->GetMoveOptions())
		: FSlotChoiceOptions::MakeOptions(SlotMachine->GetRolledSymbols(), Values);
	// A Rigged Reel lets the player throw these values away and spin again.
	if (TurnExtraSpins > 0)
	{
		Options.Add(FSlotChoiceOptions::MakeSpinAgainOption());
	}
	bSlotChoicePending = true;
	SlotChoicePlayer = BoardPC;
	BoardPC->ClientOfferSlotChoices(Options, ++SlotChoiceRequestId);

	UE_LOG(LogTemp, Log, TEXT("Board player %d choosing between %d slot values."), ActivePlayerIndex + 1, Options.Num());
}

/**
 * Server: the active player's answer to ClientOfferSlotChoices.
 * @return True if the value was accepted and the move started
 */
bool ATurnManager::ChooseSlotValue(APlayerController* RequestingPlayer, int32 ReelIndex, int32 RequestId)
{
	const TCHAR* RejectReason = nullptr;
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		RejectReason = TEXT("not the server");
	}
	else if (CurrentPhase != ETurnPhase::WaitingForSlotResult)
	{
		RejectReason = TEXT("not waiting for a slot result");
	}
	else if (!RequestingPlayer || !RegisteredPlayers.IsValidIndex(ActivePlayerIndex)
		|| RegisteredPlayers[ActivePlayerIndex] != RequestingPlayer)
	{
		RejectReason = TEXT("not the active player");
	}
	else if (!bSlotChoicePending || RequestId != SlotChoiceRequestId)
	{
		RejectReason = TEXT("no open offer with this request id");
	}
	else if (!SlotMachine || !SlotMachine->IsAwaitingChoice())
	{
		RejectReason = TEXT("the slot machine is not waiting for a choice");
	}
	else if (ReelIndex == FSlotChoiceOptions::SpinAgainIndex ? TurnExtraSpins <= 0 : !SlotMachine->GetMoveOptions().IsValidIndex(ReelIndex))
	{
		RejectReason = ReelIndex == FSlotChoiceOptions::SpinAgainIndex ? TEXT("no extra spin left") : TEXT("no such option");
	}

	if (RejectReason)
	{
		UE_LOG(LogTemp, Verbose, TEXT("Slot value choice from %s rejected (reel %d, request %d): %s."),
			*GetNameSafe(RequestingPlayer), ReelIndex, RequestId, RejectReason);
		return false;
	}

	// Close the player's panel, then move: ChooseMove fires OnMoveChosen -> HandleMoveChosen -> OnSlotResult.
	ClearSlotChoiceOffer();
	if (ReelIndex == FSlotChoiceOptions::SpinAgainIndex)
	{
		return SpinSlotAgain();
	}
	return SlotMachine->ChooseMove(ReelIndex);
}

/**
 * Uses one of this turn's extra spins: drops the values the player was offered and spins the reels again.
 * The player then picks from the new values (or spins again if they still have an extra spin).
 */
bool ATurnManager::SpinSlotAgain()
{
	if (!SlotMachine || TurnExtraSpins <= 0)
	{
		return false;
	}
	--TurnExtraSpins;

	// Free the machine without moving, as when a turn ends while it waits for a choice.
	if (SlotMachine->IsAwaitingChoice())
	{
		TGuardValue<bool> DiscardGuard(bDiscardingSlotChoice, true);
		SlotMachine->ChooseMove(0);
	}

	if (!SlotMachine->Spin())
	{
		// Let the player spin normally instead of waiting for a result that never comes.
		UE_LOG(LogTemp, Error, TEXT("Player %d's extra spin failed; back to the spin button."), ActivePlayerIndex + 1);
		SetPhase(ETurnPhase::ReadyForSlot);
		return false;
	}

	UE_LOG(LogTemp, Warning, TEXT("Player %d spins again (%d extra spin(s) left)."), ActivePlayerIndex + 1, TurnExtraSpins);
	return true;
}

void ATurnManager::ClearSlotChoiceOffer()
{
	if (!bSlotChoicePending)
	{
		return;
	}

	bSlotChoicePending = false;
	if (AChaosCarnivalPlayerController* BoardPC = SlotChoicePlayer.Get())
	{
		BoardPC->ClientClearSlotChoices();
	}
	SlotChoicePlayer.Reset();
}

void ATurnManager::CancelSlotChoice()
{
	ClearSlotChoiceOffer();

	if (!SlotMachine)
	{
		return;
	}

	// Nobody will choose any more. Without this the machine keeps waiting and the next player's spin fails.
	// A spin that is still running is freed in HandleSpinFinished when its reels stop.
	if (SlotMachine->IsAwaitingChoice())
	{
		TGuardValue<bool> DiscardGuard(bDiscardingSlotChoice, true);
		SlotMachine->ChooseMove(0);
	}

	if (bUseUmgSlotChoice)
	{
		SlotMachine->SetShowChoicePrompt(false);
	}
}
