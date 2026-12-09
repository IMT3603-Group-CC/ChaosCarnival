#include "TurnManager.h"
#include "Tiles/TileManager.h"
#include "Tiles/FallingAnvil.h"
#include "Player/Health/HealthComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Minigames/MinigameManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"

FName ATurnManager::GetShopTileTag() const
{
	return IsValid(TileManager) ? TileManager->ShopTileTag : ShopTileTag;
}

void ATurnManager::SuspendNextRound(AChaosCarnivalPlayerState& Player)
{
	if (!HasAuthority() || RoundNumber >= MaxRounds) return;
	Player.SuspendedRound = RoundNumber + 1;
	ReportSabotage(nullptr, &Player, FText::Format(NSLOCTEXT("TurnManager", "RoundSuspension",
		"{0} sits out round {1}, including its minigames."), GetPlayerLabel(Player.BoardPlayerIndex), Player.SuspendedRound));
}

void ATurnManager::DropAnvil(AChaosCarnivalPlayerState& Player)
{
	if (!HasAuthority() || CurrentPhase != ETurnPhase::ResolvingTile || GetBoardPlayerState(ActivePlayerIndex) != &Player) return;
	APawn* Pawn = RegisteredPlayers[ActivePlayerIndex]->GetPawn();
	if (!IsValid(Pawn)) return;

	const FVector Impact = Pawn->GetActorLocation() + FVector::UpVector * Pawn->GetSimpleCollisionHalfHeight();
	AFallingAnvil* Anvil = GetWorld()->SpawnActor<AFallingAnvil>(Impact, Pawn->GetActorRotation());
	if (!Anvil) return;
	Anvil->OnImpact.BindUObject(this, &ATurnManager::HandleAnvilImpact, TWeakObjectPtr<AChaosCarnivalPlayerState>(&Player));
	SetPhase(ETurnPhase::DroppingAnvil);
}

void ATurnManager::HandleAnvilImpact(TWeakObjectPtr<AChaosCarnivalPlayerState> Target)
{
	AChaosCarnivalPlayerState* Player = Target.Get();
	if (!Player || CurrentPhase != ETurnPhase::DroppingAnvil || GetBoardPlayerState(ActivePlayerIndex) != Player) return;
	if (BlockHitWithShield(ActivePlayerIndex))
	{
		ShowItemHit(Player, nullptr, GetShields(ActivePlayerIndex), true);
	}
	else if (UHealthComponent* Health = Player->GetHealthComponent())
	{
		FDamageInfo Hit;
		Hit.Amount = 5;
		Hit.SourceType = EDamageSourceType::Trap;
		Hit.DamageCauser = Player->CurrentTile;
		ShowItemHit(Player, nullptr, Hit.Amount, false);
		Health->ApplyDamage(Hit);
	}
	// Lethal damage can already have ended the turn or the match.
	if (CurrentPhase == ETurnPhase::DroppingAnvil) SetPhase(ETurnPhase::ResolvingTile);
}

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
	AChaosCarnivalPlayerState* PS = GetBoardPlayerState(ActivePlayerIndex);
	AActor* LandingTile = PS ? PS->CurrentTile.Get() : nullptr;

	// A rival's trap goes off first. It can knock the player out, which ends their turn.
	const int32 LandingPlayer = ActivePlayerIndex;
	TriggerTrap(LandingPlayer, LandingTile);
	if (CurrentPhase != ETurnPhase::ResolvingTile || ActivePlayerIndex != LandingPlayer)
	{
		return;
	}
	APlayerController* Controller = RegisteredPlayers.IsValidIndex(LandingPlayer) ? RegisteredPlayers[LandingPlayer].Get() : nullptr;
	if (IsValid(TileManager) && TileManager->ResolveLanding(*this, LandingTile, PS, Controller, MinigameManager))
	{
		bPlayingTileMinigame = true;
		SetPhase(ETurnPhase::PlayingMinigame);
	}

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
