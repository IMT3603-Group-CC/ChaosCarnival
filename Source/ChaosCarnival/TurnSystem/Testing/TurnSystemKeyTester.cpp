#include "TurnSystemKeyTester.h"

#include "../TurnManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"
#include "Player/Health/DamageInfo.h"

namespace
{
	// Fixed ids so the status lines are replaced every frame instead of piling up.
	constexpr int32 StatusMessageId = 9001;
	constexpr int32 HelpMessageId = 9002;
	constexpr int32 HealthMessageId = 9003;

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

#if UE_BUILD_SHIPPING
	// Test tool only: in shipping builds the test keys and status text are off, even if it is placed in a level.
	SetActorTickEnabled(false);
#else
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
#endif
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
	if (!TurnManager->IsTurnRunning())
	{
		return;
	}
	if (TurnManager->GetCurrentPhase() == ETurnPhase::Moving)
	{
		const int32 PressedIndex = GetPressedNumberKey(PlayerController);
		if (!TurnManager->PendingPathChoices.IsEmpty() && PressedIndex != INDEX_NONE)
		{
			const bool bAccepted = TryChooseBoardPath(PressedIndex);
			ShowMessage(bAccepted ? TEXT("Path chosen; movement continues.") : TEXT("That path is unavailable."),
				bAccepted ? FColor::Green : FColor::Orange);
		}
		return;
	}
	const int32 ActivePlayer = TurnManager->GetActivePlayerIndex();

	// The reels stopped and the active player's panel is open: number keys pick a reel for them.
	if (TurnManager->GetCurrentPhase() == ETurnPhase::WaitingForSlotResult && TurnManager->bSlotChoicePending)
	{
		const int32 PressedIndex = GetPressedNumberKey(PlayerController);
		if (PressedIndex != INDEX_NONE)
		{
			const bool bAccepted = TryChooseSlotValue(PressedIndex);
			ShowMessage(bAccepted
					? FString::Printf(TEXT("[%d] Reel %d picked for Player %d; movement starts."), PressedIndex + 1, PressedIndex + 1, ActivePlayer + 1)
					: FString::Printf(TEXT("[%d] There is no reel %d to pick."), PressedIndex + 1, PressedIndex + 1),
				bAccepted ? FColor::Green : FColor::Orange);
			return;
		}
	}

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
			ShowMessage(TEXT("[3] Blocked: a slot machine is connected, pick one of its values instead"), FColor::Orange);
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
	else if (PlayerController->WasInputKeyJustPressed(EKeys::Zero))
	{
		// Kill through health, so it is the same death as H. Without health, eliminate directly.
		RunAction(
			FString::Printf(TEXT("[0] Kill Player %d"), ActivePlayer + 1),
			[&]()
			{
				if (UHealthComponent* Health = GetPlayerHealth(ActivePlayer))
				{
					FDamageInfo Damage;
					Damage.Amount = Health->GetHealth();
					Health->ApplyDamage(Damage);
				}
				else
				{
					TurnManager->EliminatePlayer(ActivePlayer);
				}
			}
		);
	}
	else if (PlayerController->WasInputKeyJustPressed(EKeys::H))
	{
		HurtActivePlayer();
	}
}

void ATurnSystemKeyTester::HurtActivePlayer()
{
	const int32 ActivePlayer = TurnManager->GetActivePlayerIndex();

	if (TurnManager->isGameOver())
	{
		ShowMessage(TEXT("[H] Blocked: the game is over"), FColor::Orange);
		return;
	}

	UHealthComponent* Health = GetPlayerHealth(ActivePlayer);
	if (!Health)
	{
		ShowMessage(FString::Printf(TEXT("[H] Player %d has not joined yet, so has no health"), ActivePlayer + 1), FColor::Orange);
		return;
	}

	//TODO: Remove when items deal damage. Only here to test death and elimination.
	FDamageInfo Damage;
	Damage.Amount = TestDamageAmount;
	Damage.SourceType = EDamageSourceType::Unknown;

	const int32 HealthBefore = Health->GetHealth();
	const int32 Applied = Health->ApplyDamage(Damage);

	if (Applied == 0)
	{
		ShowMessage(FString::Printf(TEXT("[H] Player %d took no damage (already dead, or this window is not the server)"), ActivePlayer + 1), FColor::Orange);
		return;
	}

	ShowMessage(
		FString::Printf(TEXT("[H] Player %d took %d damage (%d -> %d health)"),
			ActivePlayer + 1, Applied, HealthBefore, Health->GetHealth()),
		FColor::Green
	);

	if (!Health->IsDead())
	{
		return;
	}

	// Death should eliminate the player and pass the turn on, the same as key 0.
	if (TurnManager->IsPlayerEliminated(ActivePlayer))
	{
		const FString Next = TurnManager->IsTurnRunning()
			? FString::Printf(TEXT("Player %d's turn"), TurnManager->GetActivePlayerIndex() + 1)
			: PhaseName(TurnManager->GetCurrentPhase());

		ShowMessage(FString::Printf(TEXT("[H] Player %d died -> %s"), ActivePlayer + 1, *Next), FColor::Green);
	}
	else
	{
		ShowMessage(FString::Printf(TEXT("[H] Player %d died but was NOT eliminated (see Output Log)"), ActivePlayer + 1), FColor::Red);
	}
}

UHealthComponent* ATurnSystemKeyTester::GetPlayerHealth(int32 PlayerIndex) const
{
	const AChaosCarnivalPlayerState* Player = TurnManager->GetBoardPlayerState(PlayerIndex);
	return Player ? Player->GetHealthComponent() : nullptr;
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

bool ATurnSystemKeyTester::TryChooseSlotValue(int32 ReelIndex)
{
	// Same rule as paths: only the server test actor may pick for another player.
	if (GetNetMode() == NM_Client || !IsValid(TurnManager)
		|| !TurnManager->RegisteredPlayers.IsValidIndex(TurnManager->ActivePlayerIndex))
	{
		return false;
	}
	return TurnManager->ChooseSlotValue(
		TurnManager->RegisteredPlayers[TurnManager->ActivePlayerIndex],
		ReelIndex, TurnManager->SlotChoiceRequestId);
}

int32 ATurnSystemKeyTester::GetPressedNumberKey(const APlayerController* PlayerController)
{
	const FKey Keys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
		EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Keys); ++Index)
	{
		if (PlayerController->WasInputKeyJustPressed(Keys[Index]))
		{
			return Index;
		}
	}
	return INDEX_NONE;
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
	const TCHAR* Hint = !TurnManager->HasSlotMachine()
		? TEXT("press 3 for a result")
		: TurnManager->bUseUmgSlotChoice
			? TEXT("they pick a value in their Slot Choice panel, or press 1-4 here when the reels stop")
			: TEXT("click a value in the slot machine's prompt");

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

	const int32 LastPlayerStanding = TurnManager->GetLastPlayerStanding();
	const FString GameOverStatus = LastPlayerStanding != INDEX_NONE
		? FString::Printf(TEXT("GAME OVER: Player %d is the last player standing"), LastPlayerStanding + 1)
		: FString::Printf(TEXT("GAME OVER after %d rounds"), TurnManager->GetRoundNumber());

	const FString TurnStatus = TurnManager->IsTurnRunning()
		? FString::Printf(TEXT("Player %d of %d"), TurnManager->GetActivePlayerIndex() + 1, TurnManager->GetPlayerCount())
		: TEXT("No active board turn");
	const FString Status = TurnManager->GetCurrentPhase() == ETurnPhase::GameOver
		? GameOverStatus
		: FString::Printf(
			TEXT("Round %d/%d  |  %s  |  Players left: %d  |  Phase: %s  |  Slot: %s"),
			TurnManager->GetRoundNumber(),
			TurnManager->GetMaxRounds(),
			*TurnStatus,
			TurnManager->GetRemainingPlayerCount(),
			*PhaseName(TurnManager->GetCurrentPhase()),
			TurnManager->HasSlotMachine() ? TEXT("machine") : TEXT("keys (3)")
		);

	// Duration 0 = show for one frame. Re-added every tick, so it stays on screen.
	GEngine->AddOnScreenDebugMessage(StatusMessageId, 0.f, FColor::Yellow, Status);

	// One entry per player, for example "P1 75/100 (turn)" or "P2 DEAD".
	FString HealthLine = TEXT("Health:");
	for (int32 PlayerIndex = 0; PlayerIndex < TurnManager->GetPlayerCount(); PlayerIndex++)
	{
		const UHealthComponent* Health = GetPlayerHealth(PlayerIndex);

		FString PlayerHealth;
		if (TurnManager->IsPlayerEliminated(PlayerIndex) || (Health && Health->IsDead()))
		{
			PlayerHealth = TEXT("DEAD");
		}
		else if (!Health)
		{
			// Players are registered once they have a pawn on the start tile.
			PlayerHealth = TEXT("not joined");
		}
		else
		{
			PlayerHealth = FString::Printf(TEXT("%d/%d"), Health->GetHealth(), Health->GetMaxHealth());
		}

		const bool bIsTurn = TurnManager->IsTurnRunning() && PlayerIndex == TurnManager->GetActivePlayerIndex();
		HealthLine += FString::Printf(TEXT("%s P%d %s%s"),
			PlayerIndex > 0 ? TEXT("   |  ") : TEXT(""),
			PlayerIndex + 1,
			*PlayerHealth,
			bIsTurn ? TEXT(" (turn)") : TEXT(""));
	}

	GEngine->AddOnScreenDebugMessage(HealthMessageId, 0.f, FColor::Cyan, HealthLine);

	const TCHAR* TurnHelp = TurnManager->HasSlotMachine()
		? TEXT("Turn: 1 Skip > 2 Spin > pick value (panel, or 1-4 when reels stop) > move > 5 Tile done | Fork: 1 or 2 chooses a path for the active player | 9 Whole turn")
		: TEXT("Turn: 1 Skip > 2 Slot > 3 Result > move > 5 Tile done | Fork: 1 or 2 chooses a path for the active player | 9 Whole turn");
	const FString Help = FString::Printf(
		TEXT("%s\nPlayers: 0 Kill active player   |   H Hurt active player (%d damage, dies at 0 health)"),
		TurnHelp,
		TestDamageAmount
	);

	GEngine->AddOnScreenDebugMessage(HelpMessageId, 0.f, FColor::Silver, Help);
}

void ATurnSystemKeyTester::ShowMessage(const FString& Message, const FColor& Color, float Seconds) const
{
	UE_LOG(LogTemp, Display, TEXT("TurnSystemKeyTester: %s"), *Message);

	if (GEngine && bShowStatusOnScreen)
	{
		GEngine->AddOnScreenDebugMessage(-1, Seconds, Color, Message);
	}
}
