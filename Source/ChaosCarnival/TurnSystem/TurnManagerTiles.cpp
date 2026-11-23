#include "TurnManager.h"
#include "Minigames/MinigameManager.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "ShopTransactionComponent.h"

/**
 * Called by the movement system when the player has finished moving.
 */
void ATurnManager::OnMovementFinished()
{
	if (GetNetMode() == NM_Client) return;
	if (PendingMovementSteps > 0) return;
	// Check if the current phase is moving
	if (CurrentPhase != ETurnPhase::Moving)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Movement finish rejected: Not in the moving phase.")
		);

		return;
	}
	
	// Update the current phase to resolving tile effect
	SetPhase(ETurnPhase::ResolvingTile);
	
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d finished moving. Resolving landing tile effect."),
		ActivePlayerIndex + 1
	);
	
	// A minigame tile starts a minigame for every player. The turn ends when they are back on the board.
	const AChaosCarnivalPlayerState* PS = GetBoardPlayerState(ActivePlayerIndex);
	const AActor* LandingTile = PS ? PS->CurrentTile.Get() : nullptr;

	// A rival's trap goes off first. It can knock the player out, which ends their turn.
	TriggerTrap(ActivePlayerIndex, PS ? PS->CurrentTile.Get() : nullptr);
	if (CurrentPhase != ETurnPhase::ResolvingTile)
	{
		return;
	}
	if (IsValid(LandingTile) && LandingTile->ActorHasTag(MinigameTileTag))
	{
		if (MinigameManager && MinigameManager->StartRandomMinigame())
		{
			bPlayingTileMinigame = true;
			SetPhase(ETurnPhase::PlayingMinigame);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on minigame tile %s. Starting a minigame."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName()
			);

			return;
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Player %d landed on minigame tile %s, but no minigame could start."),
			ActivePlayerIndex + 1,
			*LandingTile->GetName()
		);
	}

	// Blue tiles give tickets, red tiles take them.
	UTicketComponent* Tickets = PS ? PS->GetTicketComponent() : nullptr;
	if (IsValid(LandingTile) && Tickets)
	{
		if (LandingTile->ActorHasTag(BlueTileTag))
		{
			Tickets->AddTickets(TileTicketAmount);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on blue tile %s and got %d tickets."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName(),
				TileTicketAmount
			);
		}
		else if (LandingTile->ActorHasTag(RedTileTag))
		{
			// SpendTickets refuses when there aren't enough, so take what the player has.
			const int32 Taken = FMath::Min(TileTicketAmount, Tickets->GetTickets());
			Tickets->SpendTickets(Taken);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on red tile %s and lost %d tickets."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName(),
				Taken
			);
		}
	}

	// Shop tiles open the shop on the player's own machine. The turn waits here until they press End turn.
	if (IsValid(LandingTile) && LandingTile->ActorHasTag(ShopTileTag))
	{
		APlayerController* PC = RegisteredPlayers.IsValidIndex(ActivePlayerIndex) ? RegisteredPlayers[ActivePlayerIndex].Get() : nullptr;
		UShopTransactionComponent* Shop = IsValid(PC) ? PC->FindComponentByClass<UShopTransactionComponent>() : nullptr;
		if (Shop)
		{
			Shop->ClientOpenShop(LandingTile);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d landed on shop tile %s. Opening the shop."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName()
			);
		}
		else
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Player %d landed on shop tile %s, but their controller has no ShopTransactionComponent."),
				ActivePlayerIndex + 1,
				*LandingTile->GetName()
			);
		}
	}

	//TODO: Notify the tile system to resolve other landing tile effects. It should call OnTileResolved() when done.
}

/**
 * Called when the landing tile's effect is done. Ends the turn.
 */
void ATurnManager::OnTileResolved()
{
	if (GetNetMode() == NM_Client) return;
	// Check if the current phase is resolving tile effect
	if (CurrentPhase != ETurnPhase::ResolvingTile)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Tile effect resolution rejected: Not in the resolving-tile phase.")
		);

		return;
	}
	
	EndTurn();
}
