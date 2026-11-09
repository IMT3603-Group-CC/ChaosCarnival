#include "TurnSystemKeyTester.h"

#include "../TurnManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// Fixed ids so the status lines are replaced every frame instead of piling up.
	constexpr int32 StatusMessageId = 9001;
	constexpr int32 HelpMessageId = 9002;

	FString PhaseName(ETurnPhase Phase)
	{
		return UEnum::GetDisplayValueAsText(Phase).ToString();
	}
}

ATurnSystemKeyTester::ATurnSystemKeyTester()
{
	// Ticks every frame to check for key presses.
	PrimaryActorTick.bCanEverTick = true;
}

void ATurnSystemKeyTester::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_Client)
	{
		SetActorTickEnabled(false);
		return;
	}

	if (!TurnManager)
	{
		TurnManager = Cast<ATurnManager>(
			UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass())
		);
	}

	if (!TurnManager)
	{
		UE_LOG(LogTemp, Error, TEXT("TurnSystemKeyTester: No TurnManager in the level. Drag one in from C++ Classes."));
		ShowMessage(TEXT("TurnSystemKeyTester: no TurnManager in the level!"), FColor::Red, 30.f);
		return;
	}

	TurnManager->OnSlotRequested.AddDynamic(this, &ATurnSystemKeyTester::HandleSlotRequested);
	TurnManager->OnGameOver.AddDynamic(this, &ATurnSystemKeyTester::HandleGameOver);
	TurnManager->OnMoveRequested.AddDynamic(this, &ATurnSystemKeyTester::HandleMoveRequested);
}

void ATurnSystemKeyTester::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!TurnManager)
	{
		return;
	}

	if (bFinishTurnAfterMove && TurnManager->GetCurrentPhase() == ETurnPhase::ResolvingTile)
	{
		bFinishTurnAfterMove = false;
		TurnManager->OnTileResolved();
		ShowMessage(TEXT("[9] Turn finished after board movement"), FColor::Green);
	}

	if (APlayerController* PlayerController = GetWorld()->GetFirstPlayerController())
	{
		HandleKeys(PlayerController);
	}

	if (bShowStatusOnScreen)
	{
		ShowStatus();
	}
}

void ATurnSystemKeyTester::HandleKeys(APlayerController* PlayerController)
{
	if (TurnManager->GetCurrentPhase() == ETurnPhase::Moving)
	{
		if (!TurnManager->PendingPathChoices.IsEmpty())
		{
			const FKey Keys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
				EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Keys); ++Index)
			{
				if (PlayerController->WasInputKeyJustPressed(Keys[Index]))
				{
					const bool bAccepted = TryChooseBoardPath(Index);
					ShowMessage(bAccepted ? TEXT("Path chosen; movement continues.") : TEXT("That path is unavailable."),
						bAccepted ? FColor::Green : FColor::Orange);
					break;
				}
			}
		}
		return;
	}
	const int32 ActivePlayer = TurnManager->GetActivePlayerIndex();

	if (PlayerController->WasInputKeyJustPressed(EKeys::One))
	{
		RunAction(TEXT("[1] Skip item"), [&]() { TurnManager->SkipItem(ActivePlayer); });
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Two))
	{
		RunAction(TEXT("[2] Activate slot"), [&]() { TurnManager->ActivateSlot(ActivePlayer); });
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Three))
	{
		if (TurnManager->HasSlotMachine())
		{
			// A fake result would skip the real slot machine and leave it waiting for a choice.
			ShowMessage(TEXT("[3] Blocked: a slot machine is connected, click a value in its prompt instead"), FColor::Orange);
		}
		else
		{
			const int32 Steps = FMath::RandRange(1, 7);
			RunAction(
				FString::Printf(TEXT("[3] Slot result: %d steps"), Steps),
				[&]() { TurnManager->OnSlotResult(Steps); }
			);
		}
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Four))
	{
		ShowMessage(TEXT("[4] Board movement finishes automatically; press 5 to resolve the tile."), FColor::Orange);
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Five))
	{
		RunAction(TEXT("[5] Tile resolved"), [&]() { TurnManager->OnTileResolved(); });
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Six))
	{
		RunAction(TEXT("[6] Use item"), [&]() { TurnManager->UseItem(ActivePlayer); });
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Seven))
	{
		RunAction(TEXT("[7] Item use finished"), [&]() { TurnManager->OnItemUseFinished(); });
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Eight))
	{
		// Pick a player who is NOT active. With only one player, use an invalid index instead.
		const int32 PlayerCount = TurnManager->GetPlayerCount();
		const int32 WrongPlayer = PlayerCount > 1 ? (ActivePlayer + 1) % PlayerCount : 1;

		RunAction(
			FString::Printf(TEXT("[8] Player %d tries to skip"), WrongPlayer + 1),
			[&]() { TurnManager->SkipItem(WrongPlayer); },
			true
		);
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Nine))
	{
		if (TurnManager->HasSlotMachine())
		{
			// The real slot machine gives the result. HandleMoveRequested finishes the turn after the click.
			RunAction(TEXT("[9] Whole turn: skip item + spin"), [&]()
			{
				TurnManager->SkipItem(ActivePlayer);
				bFinishTurnAfterMove = TurnManager->ActivateSlot(ActivePlayer);
			});
		}
		else
		{
			RunAction(TEXT("[9] Whole turn"), [&]()
			{
				TurnManager->SkipItem(ActivePlayer);
				TurnManager->ActivateSlot(ActivePlayer);
				bFinishTurnAfterMove = true;
				TurnManager->OnSlotResult(FMath::RandRange(1, 7));
			});
		}
	}
}

bool ATurnSystemKeyTester::TryChooseBoardPath(int32 ChoiceIndex)
{
	// Only the server test actor may drive another player's choice.
	if (GetNetMode() == NM_Client || !IsValid(TurnManager)
		|| !TurnManager->RegisteredPlayers.IsValidIndex(TurnManager->ActivePlayerIndex))
	{
		return false;
	}
	return TurnManager->ChooseBoardPath(
		TurnManager->RegisteredPlayers[TurnManager->ActivePlayerIndex],
		ChoiceIndex, TurnManager->PathChoiceRequestId);
}

void ATurnSystemKeyTester::RunAction(const FString& Label, TFunctionRef<void()> Action, bool bShouldBeRejected)
{
	const ETurnPhase PhaseBefore = TurnManager->GetCurrentPhase();
	const int32 PlayerBefore = TurnManager->GetActivePlayerIndex();
	const int32 RoundBefore = TurnManager->GetRoundNumber();

	Action();

	const ETurnPhase PhaseAfter = TurnManager->GetCurrentPhase();
	const bool bAccepted = PhaseAfter != PhaseBefore
		|| TurnManager->GetActivePlayerIndex() != PlayerBefore
		|| TurnManager->GetRoundNumber() != RoundBefore;

	if (bAccepted == !bShouldBeRejected)
	{
		const FString Result = bAccepted
			? FString::Printf(TEXT("OK -> %s"), *PhaseName(PhaseAfter))
			: TEXT("rejected, as it should be");
		ShowMessage(FString::Printf(TEXT("%s: %s"), *Label, *Result), FColor::Green);
	}
	else
	{
		const FString Result = bAccepted
			? FString::Printf(TEXT("ACCEPTED but should have been rejected! -> %s"), *PhaseName(PhaseAfter))
			: FString::Printf(TEXT("rejected, still %s (see Output Log)"), *PhaseName(PhaseAfter));
		ShowMessage(FString::Printf(TEXT("%s: %s"), *Label, *Result), FColor::Red);
	}
}

void ATurnSystemKeyTester::HandleSlotRequested(int32 PlayerIndex)
{
	const TCHAR* Hint = TurnManager->HasSlotMachine()
		? TEXT("click a value in the slot machine's prompt")
		: TEXT("press 3 for a result");

	ShowMessage(
		FString::Printf(TEXT("Slot requested for Player %d (%s)"), PlayerIndex + 1, Hint),
		FColor::Cyan
	);
}

void ATurnSystemKeyTester::HandleMoveRequested(int32 PlayerIndex, int32 Steps)
{
	// Key 3 reports its own result, so only report results that came from the slot machine.
	if (TurnManager->HasSlotMachine())
	{
		ShowMessage(
			FString::Printf(
				TEXT("Slot machine result: Player %d moves %d steps -> %s"),
				PlayerIndex + 1,
				Steps,
				*PhaseName(TurnManager->GetCurrentPhase())
			),
			FColor::Green
		);
	}

}

void ATurnSystemKeyTester::HandleGameOver()
{
	ShowMessage(TEXT("GAME OVER event received"), FColor::Orange, 10.f);
}

void ATurnSystemKeyTester::ShowStatus() const
{
	if (!GEngine)
	{
		return;
	}

	const FString Status = TurnManager->GetCurrentPhase() == ETurnPhase::GameOver
		? FString::Printf(TEXT("GAME OVER after %d rounds"), TurnManager->GetRoundNumber())
		: FString::Printf(
			TEXT("Round %d/%d  |  Player %d of %d  |  Phase: %s  |  Slot: %s"),
			TurnManager->GetRoundNumber(),
			TurnManager->GetMaxRounds(),
			TurnManager->GetActivePlayerIndex() + 1,
			TurnManager->GetPlayerCount(),
			*PhaseName(TurnManager->GetCurrentPhase()),
			TurnManager->HasSlotMachine() ? TEXT("machine") : TEXT("keys (3)")
		);

	// Duration 0 = show for one frame. Re-added every tick, so it stays on screen.
	GEngine->AddOnScreenDebugMessage(StatusMessageId, 0.f, FColor::Yellow, Status);
	const TCHAR* Help = TurnManager->HasSlotMachine()
		? TEXT("Turn: 1 Skip > 2 Spin > click value > move > 5 Tile done | Fork: 1 or 2 chooses a path for the active player | 9 Whole turn")
		: TEXT("Turn: 1 Skip > 2 Slot > 3 Result > move > 5 Tile done | Fork: 1 or 2 chooses a path for the active player | 9 Whole turn");

	GEngine->AddOnScreenDebugMessage(HelpMessageId, 0.f, FColor::Silver, Help);
}

void ATurnSystemKeyTester::ShowMessage(const FString& Message, const FColor& Color, float Seconds) const
{
	UE_LOG(LogTemp, Display, TEXT("TurnSystemKeyTester: %s"), *Message);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, Seconds, Color, Message);
	}
}
