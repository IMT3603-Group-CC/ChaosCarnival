#include "CarnivalHudWidget.h"
#include "PlayerCardWidget.h"
#include "Components/PanelWidget.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/PlayerStatus/PlayerStatusComponent.h"


/**
 * @brief Shows the current players right away and starts the refresh timer.
 */
void UCarnivalHudWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The HUD only displays information, so mouse clicks pass through to the game
	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (IsDesignTime()) return;

	RefreshHud();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimer, this, &UCarnivalHudWidget::RefreshHud, RefreshInterval, true);
	}
}

/**
 * @brief Stops the refresh timer when the widget is removed.
 */
void UCarnivalHudWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	Super::NativeDestruct();
}

/**
 * @brief Creates, removes, re-orders and updates the cards to match the current players.
 * Cards are only touched when something about them changed.
 */
void UCarnivalHudWidget::RefreshHud()
{
	if (!CardContainer) return;

	if (!PlayerCardClass)
	{
		if (!bWarnedMissingCardClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("CarnivalHudWidget: PlayerCardClass is not set on %s."), *GetClass()->GetName());
			bWarnedMissingCardClass = true;
		}
		return;
	}

	const APlayerController* PC = GetOwningPlayer();
	TArray<FCarnivalHudPlayerData> Players;
	GatherPlayerData(GetWorld(), PC ? PC->PlayerState : nullptr, Players);

	// Remove cards for players that left
	TSet<int32> CurrentIds;
	CurrentIds.Reserve(Players.Num());
	for (const FCarnivalHudPlayerData& Player : Players)
	{
		CurrentIds.Add(Player.PlayerId);
	}
	for (auto It = CardsByPlayerId.CreateIterator(); It; ++It)
	{
		if (!CurrentIds.Contains(It.Key()) || !It.Value())
		{
			if (It.Value())
			{
				It.Value()->RemoveFromParent();
			}
			It.RemoveCurrent();
		}
	}

	// Create cards for new players and update the ones whose data changed
	TArray<UPlayerCardWidget*> OrderedCards;
	OrderedCards.Reserve(Players.Num());
	for (const FCarnivalHudPlayerData& Player : Players)
	{
		UPlayerCardWidget* Card = CardsByPlayerId.FindRef(Player.PlayerId);
		if (!Card)
		{
			Card = CreateWidget<UPlayerCardWidget>(this, PlayerCardClass);
			if (!Card) continue;
			CardsByPlayerId.Add(Player.PlayerId, Card);
		}

		if (!Card->HasPlayerData() || Card->GetPlayerData() != Player)
		{
			Card->SetPlayerData(Player);
		}
		OrderedCards.Add(Card);
	}

	SyncCardOrder(OrderedCards);
}

/**
 * @brief Makes CardContainer's children match OrderedCards.
 *
 * Panels only update their live layout when children are added or removed, so
 * the cards from the first out-of-place one onward are removed and added back
 * in order. Cards before that are left alone; nothing happens if the order is
 * unchanged. Anything else in the container (e.g. preview cards placed in the
 * Designer) is removed.
 */
void UCarnivalHudWidget::SyncCardOrder(const TArray<UPlayerCardWidget*>& OrderedCards)
{
	const int32 ChildCount = CardContainer->GetChildrenCount();

	int32 FirstMismatch = 0;
	while (FirstMismatch < OrderedCards.Num()
		&& FirstMismatch < ChildCount
		&& CardContainer->GetChildAt(FirstMismatch) == OrderedCards[FirstMismatch])
	{
		++FirstMismatch;
	}

	if (FirstMismatch == OrderedCards.Num() && FirstMismatch == ChildCount)
	{
		return;   // already in the right order
	}

	for (int32 Index = ChildCount - 1; Index >= FirstMismatch; --Index)
	{
		CardContainer->RemoveChildAt(Index);
	}
	for (int32 Index = FirstMismatch; Index < OrderedCards.Num(); ++Index)
	{
		CardContainer->AddChild(OrderedCards[Index]);
	}
}

/**
 * @brief Collects every player's HUD values in turn order.
 */
void UCarnivalHudWidget::GatherPlayerData(const UWorld* World, const APlayerState* LocalPlayerState,
	TArray<FCarnivalHudPlayerData>& OutPlayers)
{
	OutPlayers.Reset();

	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState) return;

	// Same order on every machine: turn order first, then server-assigned player ID
	TArray<TObjectPtr<APlayerState>> SortedPlayers = GameState->PlayerArray;
	auto TurnIndexOf = [](const APlayerState& PlayerState) -> int32
	{
		const AChaosCarnivalPlayerState* CPS = Cast<const AChaosCarnivalPlayerState>(&PlayerState);
		const UPlayerStatusComponent* Status = CPS ? CPS->GetPlayerStatusComponent() : nullptr;
		return (Status && Status->GetTurnIndex() != INDEX_NONE) ? Status->GetTurnIndex() : MAX_int32;
	};
	SortedPlayers.Sort([&TurnIndexOf](const APlayerState& A, const APlayerState& B)
	{
		const int32 TurnA = TurnIndexOf(A);
		const int32 TurnB = TurnIndexOf(B);
		if (TurnA != TurnB) return TurnA < TurnB;
		return A.GetPlayerId() < B.GetPlayerId();
	});

	OutPlayers.Reserve(SortedPlayers.Num());
	for (APlayerState* PlayerStateBase : SortedPlayers)
	{
		const AChaosCarnivalPlayerState* PS = Cast<AChaosCarnivalPlayerState>(PlayerStateBase);
		// Someone who joined only to watch has no seat, so no card. Eliminated players keep theirs.
		if (!PS || PS->IsOnlyASpectator()) continue;

		// Defaults (100/100 health, 0 tickets, 0 jokers) stay if a component is missing
		FCarnivalHudPlayerData& Player = OutPlayers.AddDefaulted_GetRef();
		Player.PlayerId = PS->GetPlayerId();
		Player.PlayerName = PS->GetPlayerName();
		Player.Initials = FCarnivalHudPlayerData::MakeInitials(Player.PlayerName);
		Player.CharacterIndex = PS->GetCharacterIndex();

		if (const UHealthComponent* Health = PS->GetHealthComponent())
		{
			Player.Health = Health->GetHealth();
			Player.MaxHealth = Health->GetMaxHealth();
			Player.bDead = Health->IsDead();
		}
		if (const UTicketComponent* Tickets = PS->GetTicketComponent())
		{
			Player.Tickets = Tickets->GetTickets();
		}
		if (const UJokerCardComponent* JokerCards = PS->GetJokerCardComponent())
		{
			Player.Jokers = JokerCards->GetJokerCards();
		}

		Player.bEliminated = PS->IsSpectator();   // set by TurnManager::EliminatePlayer

		const UPlayerStatusComponent* Status = PS->GetPlayerStatusComponent();
		Player.bActiveTurn = Status && Status->IsActiveTurn();
		Player.bSkipped = false;   // TODO: skipped turns once they exist
		Player.bIsLocal = (PS == LocalPlayerState);
	}
}
