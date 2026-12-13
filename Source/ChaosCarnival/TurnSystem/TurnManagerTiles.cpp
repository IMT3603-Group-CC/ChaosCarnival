#include "TurnManager.h"
#include "Tiles/TileManager.h"
#include "Monsters/BoardMonsterManager.h"
#include "Tiles/FallingAnvil.h"
#include "Player/Health/HealthComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "TimerManager.h"
#include "Minigames/MinigameManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Player/ChaosCarnivalPlayerController.h"

bool ATurnManager::CanSwapWith(int32 TargetIndex) const
{
	const auto* Active = GetBoardPlayerState(ActivePlayerIndex);
	const auto* Target = GetBoardPlayerState(TargetIndex);
	return Active && Target && !IsPlayerEliminated(TargetIndex) && IsValid(Target->CurrentTile)
		&& IsValid(Active->CurrentTile) && Active->CurrentTile != Target->CurrentTile
		&& IsValid(RegisteredPlayers[ActivePlayerIndex]->GetPawn()) && IsValid(RegisteredPlayers[TargetIndex]->GetPawn());
}

void ATurnManager::OfferPositionSwap()
{
	if (!HasAuthority() || (CurrentPhase != ETurnPhase::ResolvingTile && CurrentPhase != ETurnPhase::ChoosingSwapPlayer)) return;
	auto* Chooser = RegisteredPlayers.IsValidIndex(ActivePlayerIndex)
		? Cast<AChaosCarnivalPlayerController>(RegisteredPlayers[ActivePlayerIndex]) : nullptr;
	TArray<FText> Names;
	for (int32 Index = 0; Chooser && Index < RegisteredPlayers.Num(); ++Index)
	{
		if (!CanSwapWith(Index)) continue;
		// Keep the board index stable when a rival leaves while the picker is open.
		Names.SetNum(Index + 1);
		Names[Index] = GetPlayerLabel(Index);
	}
	if (Names.IsEmpty())
	{
		SetPhase(ETurnPhase::ResolvingTile);
		return;
	}
	SwapChooser = Chooser;
	SetPhase(ETurnPhase::ChoosingSwapPlayer);
	Chooser->ClientShowSwapPlayers(Names, RoundNumber);
}

bool ATurnManager::ChooseSwapPlayer(APlayerController* Requester, int32 TargetIndex, int32 OfferedRound)
{
	if (!HasAuthority() || CurrentPhase != ETurnPhase::ChoosingSwapPlayer || !Requester
		|| SwapChooser.Get() != Requester || OfferedRound != RoundNumber || !CanSwapWith(TargetIndex)) return false;

	auto* Active = GetBoardPlayerState(ActivePlayerIndex);
	auto* Target = GetBoardPlayerState(TargetIndex);
	Swap(Active->CurrentTile, Target->CurrentTile);
	Swap(Active->PreviousTile, Target->PreviousTile);
	RefreshTilePositions(Active->CurrentTile);
	RefreshTilePositions(Target->CurrentTile);
	Active->ForceNetUpdate();
	Target->ForceNetUpdate();
	if (MonsterManager)
	{
		MonsterManager->ReachedTile(Active->CurrentTile);
		MonsterManager->ReachedTile(Target->CurrentTile);
	}
	SetPhase(ETurnPhase::ResolvingTile);
	return true;
}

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
	APawn* Pawn = RegisteredPlayers[ActivePlayerIndex]->GetPawn();
	UBoardPawnMovementComponent* Movement = Pawn ? Pawn->FindComponentByClass<UBoardPawnMovementComponent>() : nullptr;
	const bool bBlocked = BlockHitWithShield(ActivePlayerIndex);
	if (bBlocked)
	{
		if (Movement) Movement->MulticastAnvilImpact(true, false);
		ShowItemHit(Player, nullptr, GetShields(ActivePlayerIndex), true);
	}
	else if (UHealthComponent* Health = Player->GetHealthComponent())
	{
		FDamageInfo Hit;
		Hit.Amount = 20;
		Hit.SourceType = EDamageSourceType::Trap;
		Hit.DamageCauser = Player->CurrentTile;
		if (Movement) Movement->MulticastAnvilImpact(false, Health->GetHealth() <= Hit.Amount);
		Health->ApplyDamage(Hit);
		if (CurrentPhase != ETurnPhase::DroppingAnvil) return;
		if (Movement && Movement->GetAnvilReactionDuration() > 0.f)
		{
			FTimerHandle Recovery;
			GetWorldTimerManager().SetTimer(Recovery, FTimerDelegate::CreateWeakLambda(this, [this, Target]()
			{
				if (Target.IsValid() && CurrentPhase == ETurnPhase::DroppingAnvil && GetBoardPlayerState(ActivePlayerIndex) == Target.Get())
					SetPhase(ETurnPhase::ResolvingTile);
			}), Movement->GetAnvilReactionDuration(), false);
			return;
		}
	}
	SetPhase(ETurnPhase::ResolvingTile);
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
	if (IsValid(MonsterManager) && MonsterManager->StartLanding(PS)) return;
	ResolveBoardLanding(LandingTile);
}

void ATurnManager::ResolveBoardLanding(TWeakObjectPtr<AActor> LandingTile)
{
	auto* PS = GetBoardPlayerState(ActivePlayerIndex);
	if (!LandingTile.IsValid() || !PS || PS->CurrentTile != LandingTile.Get()) return;
	APlayerController* Controller = RegisteredPlayers[ActivePlayerIndex];
	if (IsValid(TileManager) && TileManager->ResolveLanding(*this, LandingTile.Get(), PS, Controller))
		StartTileMinigame(LandingTile);
}

void ATurnManager::StartTileMinigame(TWeakObjectPtr<AActor> LandingTile)
{
	if (IsValid(MinigameManager) && IsValid(MonsterManager) &&
		MonsterManager->FinishBeforeMinigame(FSimpleDelegate::CreateUObject(this, &ThisClass::StartTileMinigame, LandingTile)))
		return;
	if (IsValid(MinigameManager) && MinigameManager->StartRandomMinigame())
	{
		bPlayingTileMinigame = true;
		SetPhase(ETurnPhase::PlayingMinigame);
		return;
	}
	auto* PS = GetBoardPlayerState(ActivePlayerIndex);
	if (IsValid(TileManager) && LandingTile.IsValid() && PS && PS->CurrentTile == LandingTile.Get())
		TileManager->ResolveTicketsAndShop(*this, LandingTile.Get(), PS, RegisteredPlayers[ActivePlayerIndex]);
}

/**
 * Starts the countdown to the end of the turn again, or stops it.
 * Called on every phase change, so leaving ResolvingTile always stops it.
 */
void ATurnManager::UpdateAutoEndTurn()
{
	if (GetNetMode() == NM_Client) return;
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(AutoEndTurnTimer);
	// The player is still in the shop: ShopClosed starts the countdown when they leave it.
	if (CurrentPhase != ETurnPhase::ResolvingTile || ShopWaitingFor.IsValid() || AutoEndTurnDelay <= 0.f) return;
	Timers.SetTimer(AutoEndTurnTimer, this, &ATurnManager::OnTileResolved, AutoEndTurnDelay, false);
}

/**
 * Holds the turn while the active player's shop is open. TileManager calls this just before it opens the shop,
 * so the turn cannot end between the landing and the shop opening on the player's machine.
 */
void ATurnManager::WaitForShop(APlayerController* Controller)
{
	if (GetNetMode() == NM_Client || CurrentPhase != ETurnPhase::ResolvingTile || !Controller
		|| !RegisteredPlayers.IsValidIndex(ActivePlayerIndex) || RegisteredPlayers[ActivePlayerIndex] != Controller)
	{
		return;
	}
	ShopWaitingFor = Controller;
	UpdateAutoEndTurn();
	UE_LOG(LogTemp, Log, TEXT("TurnManager: Player %d is shopping. The turn waits until the shop closes."),
		ActivePlayerIndex + 1);
}

/**
 * Lets the turn end again once the shop it waited for has closed.
 */
void ATurnManager::ShopClosed(APlayerController* Controller)
{
	if (GetNetMode() == NM_Client || !Controller || ShopWaitingFor.Get() != Controller) return;
	ShopWaitingFor.Reset();
	UpdateAutoEndTurn();
	UE_LOG(LogTemp, Log, TEXT("TurnManager: Player %d closed the shop. The turn can end again."), ActivePlayerIndex + 1);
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
