#include "TurnSystemKeyTester.h"

#include "../TurnManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameStateBase.h"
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

	if (bAddTestPlayers)
	{
		AddTestPlayers();
	}
}

void ATurnSystemKeyTester::AddTestPlayers()
{
	// With several windows the real players are still joining, so only fill slots when playing alone.
	AGameStateBase* GameState = GetWorld()->GetGameState();
	if (GetNetMode() != NM_Standalone || !GameState)
	{
		return;
	}

	int32 Added = 0;
	while (GameState->PlayerArray.Num() < TurnManager->GetPlayerCount())
	{
		// A new PlayerState adds itself to the GameState's PlayerArray, which is the turn order.
		AChaosCarnivalPlayerState* TestPlayer = GetWorld()->SpawnActor<AChaosCarnivalPlayerState>();
		if (!TestPlayer)
		{
			break;
		}

		TestPlayer->SetPlayerName(FString::Printf(TEXT("Test Player %d"), GameState->PlayerArray.Num()));
		TestPlayer->SetIsABot(true);

		// The TurnManager may already have bound player deaths before this player existed.
		TurnManager->RegisterPlayerState(TestPlayer);
		Added++;
	}

	if (Added > 0)
	{
		ShowMessage(FString::Printf(TEXT("Added %d test players so all %d players have health"), Added, TurnManager->GetPlayerCount()), FColor::Cyan);
	}
}

void ATurnSystemKeyTester::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!TurnManager)
	{
		return;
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
		RunAction(TEXT("[4] Movement finished"), [&]() { TurnManager->OnMovementFinished(); });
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
				TurnManager->OnSlotResult(FMath::RandRange(1, 7));
				TurnManager->OnMovementFinished();
				TurnManager->OnTileResolved();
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
		ShowMessage(FString::Printf(TEXT("[H] Player %d does not exist, so has no health"), ActivePlayer + 1), FColor::Orange);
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
		const FString Next = TurnManager->isGameOver()
			? FString(TEXT("game over"))
			: FString::Printf(TEXT("Player %d's turn"), TurnManager->GetActivePlayerIndex() + 1);

		ShowMessage(FString::Printf(TEXT("[H] Player %d died -> %s"), ActivePlayer + 1, *Next), FColor::Green);
	}
	else
	{
		ShowMessage(FString::Printf(TEXT("[H] Player %d died but was NOT eliminated (see Output Log)"), ActivePlayer + 1), FColor::Red);
	}
}

UHealthComponent* ATurnSystemKeyTester::GetPlayerHealth(int32 PlayerIndex) const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const AChaosCarnivalPlayerState* Player = GameState && GameState->PlayerArray.IsValidIndex(PlayerIndex)
		? Cast<AChaosCarnivalPlayerState>(GameState->PlayerArray[PlayerIndex])
		: nullptr;

	return Player ? Player->GetHealthComponent() : nullptr;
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

	if (bFinishTurnAfterMove)
	{
		bFinishTurnAfterMove = false;
		TurnManager->OnMovementFinished();
		TurnManager->OnTileResolved();
		ShowMessage(TEXT("[9] Turn finished after the slot result"), FColor::Green);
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

	const FString Status = TurnManager->GetCurrentPhase() == ETurnPhase::GameOver
		? GameOverStatus
		: FString::Printf(
			TEXT("Round %d/%d  |  Player %d of %d  |  Players left: %d  |  Phase: %s  |  Slot: %s"),
			TurnManager->GetRoundNumber(),
			TurnManager->GetMaxRounds(),
			TurnManager->GetActivePlayerIndex() + 1,
			TurnManager->GetPlayerCount(),
			TurnManager->GetRemainingPlayerCount(),
			*PhaseName(TurnManager->GetCurrentPhase()),
			TurnManager->HasSlotMachine() ? TEXT("machine") : TEXT("keys (3)")
		);

	// Duration 0 = show for one frame. Re-added every tick, so it stays on screen.
	GEngine->AddOnScreenDebugMessage(StatusMessageId, 0.f, FColor::Yellow, Status);

	// One entry per player, for example "P1 75/100 (turn)" or "P2 DEAD".
	const AGameStateBase* GameState = GetWorld()->GetGameState();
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
			// A player without health is not a ChaosCarnivalPlayerState, so the level uses another GameMode.
			PlayerHealth = GameState && GameState->PlayerArray.IsValidIndex(PlayerIndex)
				? TEXT("no health (wrong GameMode)")
				: TEXT("no player");
		}
		else
		{
			PlayerHealth = FString::Printf(TEXT("%d/%d"), Health->GetHealth(), Health->GetMaxHealth());
		}

		const bool bIsTurn = PlayerIndex == TurnManager->GetActivePlayerIndex() && !TurnManager->isGameOver();
		HealthLine += FString::Printf(TEXT("%s P%d %s%s"),
			PlayerIndex > 0 ? TEXT("   |  ") : TEXT(""),
			PlayerIndex + 1,
			*PlayerHealth,
			bIsTurn ? TEXT(" (turn)") : TEXT(""));
	}

	GEngine->AddOnScreenDebugMessage(HealthMessageId, 0.f, FColor::Cyan, HealthLine);

	const TCHAR* TurnHelp = TurnManager->HasSlotMachine()
		? TEXT("Turn: 1 Skip item > 2 Spin > click a value > 4 Move done > 5 Tile done   |   6 Use item > 7 Item done   |   8 Wrong player   9 Skip + spin, turn ends after the click")
		: TEXT("Turn: 1 Skip item > 2 Slot > 3 Slot result > 4 Move done > 5 Tile done   |   6 Use item > 7 Item done   |   8 Wrong player   9 Whole turn");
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

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, Seconds, Color, Message);
	}
}
