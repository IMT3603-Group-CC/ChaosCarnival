#include "Tiles/TileManager.h"
#include "TurnSystem/TurnManager.h"
#include "Minigames/MinigameManager.h"
#include "GameFramework/PlayerController.h"
#include "ShopTransactionComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"

void UBoardTileEffect::Apply_Implementation(ATurnManager*, AActor*, AChaosCarnivalPlayerState*)
{
}

void UBoardTicketEffect::Apply_Implementation(ATurnManager*, AActor*, AChaosCarnivalPlayerState* Player)
{
	UTicketComponent* Tickets = Player->GetTicketComponent();
	if (!Tickets) return;
	if (Amount >= 0)
	{
		Tickets->AddTickets(Amount);
	}
	else
	{
		Tickets->SpendTickets(-FMath::Max(Amount, -Tickets->GetTickets()));
	}
}

ATileManager::ATileManager()
{
	for (const FName Tag : {BlueTileTag, RedTileTag, ShopTileTag, MinigameTileTag, SuspensionTileTag, AnvilTileTag})
	{
		TileTypes.AddDefaulted_GetRef().TileTag = Tag;
	}
}

void ATileManager::ApplyLandingEffects(ATurnManager& Turns, AActor* Tile, AChaosCarnivalPlayerState* Player)
{
	if (!Turns.HasAuthority() || !IsValid(Tile) || !IsValid(Player)) return;
	const int32 LandingPlayer = Turns.GetActivePlayerIndex();
	for (const FBoardTileType& Type : TileTypes)
	{
		if (Type.TileTag.IsNone() || !Tile->ActorHasTag(Type.TileTag)) continue;
		for (UBoardTileEffect* Effect : Type.Effects)
		{
			if (!IsValid(Effect)) continue;
			Effect->Apply(&Turns, Tile, Player);
			if (Turns.GetCurrentPhase() != ETurnPhase::ResolvingTile || Turns.GetActivePlayerIndex() != LandingPlayer ||
				!IsValid(Tile) || !IsValid(Player) || Player->CurrentTile != Tile)
			{
				return;
			}
		}
	}
}

bool ATileManager::ResolveLanding(ATurnManager& Turns, AActor* Tile, AChaosCarnivalPlayerState* Player,
	APlayerController* Controller, AMinigameManager* Minigames)
{
	if (!HasAuthority() || !IsValid(Tile) || !IsValid(Player)) return false;

	const int32 LandingPlayer = Turns.GetActivePlayerIndex();
	ApplyLandingEffects(Turns, Tile, Player);
	if (Turns.GetCurrentPhase() != ETurnPhase::ResolvingTile || Turns.GetActivePlayerIndex() != LandingPlayer ||
		!IsValid(Tile) || !IsValid(Player) || Player->CurrentTile != Tile)
	{
		return false;
	}

	if (Tile->ActorHasTag(AnvilTileTag) && FMath::RandBool())
	{
		Turns.DropAnvil(*Player);
		return false;
	}

	if (Tile->ActorHasTag(SuspensionTileTag))
	{
		Turns.SuspendNextRound(*Player);
	}

	if (Tile->ActorHasTag(MinigameTileTag) && IsValid(Minigames) && Minigames->StartRandomMinigame())
	{
		return true;
	}

	if (UTicketComponent* Tickets = Player->GetTicketComponent())
	{
		if (Tile->ActorHasTag(BlueTileTag))
		{
			Tickets->AddTickets(TileTicketAmount);
		}
		else if (Tile->ActorHasTag(RedTileTag))
		{
			Tickets->SpendTickets(FMath::Min(TileTicketAmount, Tickets->GetTickets()));
		}
	}

	if (Tile->ActorHasTag(ShopTileTag) && IsValid(Controller))
	{
		if (auto* Shop = Controller->FindComponentByClass<UShopTransactionComponent>())
		{
			Shop->ClientOpenShop(Tile);
		}
	}
	return false;
}

bool ATileManager::IsPortalEntrance(const AActor* Tile) const
{
	return IsValid(Tile) && Tile == Portal.EntranceTile && Tile != Portal.ExitTile &&
		IsValid(Portal.ExitTile) && IsValid(Portal.EntranceGate) && IsValid(Portal.ExitGate);
}
