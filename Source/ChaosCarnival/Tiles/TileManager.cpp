#include "Tiles/TileManager.h"
#include "Audio/GameSounds.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TurnSystem/TurnManager.h"
#include "GameFramework/PlayerController.h"
#include "ShopTransactionComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/PlayerResources/TicketComponent.h"

void UBoardTileEffect::Apply_Implementation(ATurnManager*, AActor*, AChaosCarnivalPlayerState*)
{
}

void UBoardTicketEffect::Apply_Implementation(ATurnManager* TurnManager, AActor*, AChaosCarnivalPlayerState* Player)
{
	UTicketComponent* Tickets = Player->GetTicketComponent();
	if (!Tickets) return;
	const UGameSounds& Sounds = UGameSounds::Get();
	if (Amount >= 0)
	{
		Tickets->AddTickets(Amount);
		if (TurnManager) TurnManager->PlaySoundForEveryone(Sounds.TicketsGain);
	}
	else
	{
		Tickets->SpendTickets(-FMath::Max(Amount, -Tickets->GetTickets()));
		if (TurnManager) TurnManager->PlaySoundForEveryone(Sounds.TicketsLose);
	}
}

ATileManager::ATileManager()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	for (const FName Tag : {BlueTileTag, RedTileTag, ShopTileTag, MinigameTileTag, SuspensionTileTag, AnvilTileTag, SwapTileTag})
	{
		TileTypes.AddDefaulted_GetRef().TileTag = Tag;
	}
}

void ATileManager::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) PickActiveJokerTile();
	RefreshJokerTiles();
}

void ATileManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATileManager, ActiveJokerTile);
}

void ATileManager::PickActiveJokerTile()
{
	TArray<AActor*> Candidates;
	for (AActor* Tile : JokerTiles)
	{
		if (IsValid(Tile)) Candidates.AddUnique(Tile);
	}
	if (Candidates.Num() > 1) Candidates.RemoveSingleSwap(ActiveJokerTile.Get());
	ActiveJokerTile = Candidates.IsEmpty() ? nullptr : Candidates[FMath::RandHelper(Candidates.Num())];
}

void ATileManager::RefreshJokerTiles()
{
	for (AActor* Tile : JokerTiles)
	{
		UMaterialInterface* Material = Tile == ActiveJokerTile ? ActiveJokerMaterial : InactiveJokerMaterial;
		if (!IsValid(Tile) || !Material) continue;
		if (auto* Mesh = Tile->FindComponentByClass<UStaticMeshComponent>())
		{
			Mesh->SetMaterial(0, Material);
		}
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
	APlayerController* Controller)
{
	if (!HasAuthority() || !IsValid(Tile) || !IsValid(Player)) return false;

	const int32 LandingPlayer = Turns.GetActivePlayerIndex();
	ApplyLandingEffects(Turns, Tile, Player);
	if (Turns.GetCurrentPhase() != ETurnPhase::ResolvingTile || Turns.GetActivePlayerIndex() != LandingPlayer ||
		!IsValid(Tile) || !IsValid(Player) || Player->CurrentTile != Tile)
	{
		return false;
	}

	if (Tile == ActiveJokerTile)
	{
		if (UJokerCardComponent* Cards = Player->GetJokerCardComponent())
		{
			PickActiveJokerTile();
			RefreshJokerTiles();
			ForceNetUpdate();
			Cards->AddJokerCards(1);
		}
		return false;
	}

	if (Tile->ActorHasTag(SwapTileTag))
	{
		Turns.OfferPositionSwap();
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

	if (Tile->ActorHasTag(MinigameTileTag))
		return true;

	ResolveTicketsAndShop(Turns, Tile, Player, Controller);
	return false;
}

void ATileManager::ResolveTicketsAndShop(ATurnManager& Turns, AActor* Tile, AChaosCarnivalPlayerState* Player, APlayerController* Controller)
{
	if (UTicketComponent* Tickets = Player->GetTicketComponent())
	{
		if (Tile->ActorHasTag(BlueTileTag))
		{
			Tickets->AddTickets(TileTicketAmount);
			Turns.PlaySoundForEveryone(UGameSounds::Get().TicketsGain);
		}
		else if (Tile->ActorHasTag(RedTileTag))
		{
			Tickets->SpendTickets(FMath::Min(TileTicketAmount, Tickets->GetTickets()));
			Turns.PlaySoundForEveryone(UGameSounds::Get().TicketsLose);
		}
	}

	if (Tile->ActorHasTag(ShopTileTag) && IsValid(Controller))
	{
		if (auto* Shop = Controller->FindComponentByClass<UShopTransactionComponent>())
		{
			// Before the RPC: on the host it runs straight away, and a shop that cannot open reports back inside it.
			Turns.WaitForShop(Controller);
			Shop->ClientOpenShop(Tile);
		}
	}
}

bool ATileManager::IsPortalEntrance(const AActor* Tile) const
{
	return IsValid(Tile) && Tile == Portal.EntranceTile && Tile != Portal.ExitTile &&
		IsValid(Portal.ExitTile) && IsValid(Portal.EntranceGate) && IsValid(Portal.ExitGate);
}
