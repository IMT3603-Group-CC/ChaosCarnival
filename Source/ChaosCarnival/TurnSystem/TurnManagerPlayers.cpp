#include "TurnManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Player/Health/HealthComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Settings/ChaosCarnivalSettings.h"

#define LOCTEXT_NAMESPACE "TurnManager"

/**
 * Removes a player from the match. Ends the game if only one player is left.
 * @param PlayerIndex The player to eliminate
 * @return True if the player was eliminated
 */
bool ATurnManager::EliminatePlayer(int32 PlayerIndex)
{
	if (!HasAuthority())
	{
		return false;
	}

	// Only eliminate players while the match is running
	if (CurrentPhase == ETurnPhase::NotStarted || isGameOver())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Elimination rejected: The match is not running.")
		);

		return false;
	}

	// Check if the player exists and is still in the match
	if (PlayerIndex < 0 || PlayerIndex >= PlayerCount || IsPlayerEliminated(PlayerIndex))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Elimination rejected: Player %d is not in the match."),
			PlayerIndex + 1
		);

		return false;
	}

	EliminatedPlayers.Add(PlayerIndex);
	UpdatePlayerStatuses();

	// Mark the engine PlayerState as a spectator. They keep their board pawn and camera,
	// and the MinigameManager shows them the minigames they are no longer in.
	if (AChaosCarnivalPlayerState* PlayerState = GetBoardPlayerState(PlayerIndex))
	{
		PlayerState->SetIsSpectator(true);
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Player %d was eliminated. %d players remain."),
		PlayerIndex + 1,
		GetRemainingPlayerCount()
	);

	OnPlayerEliminated.Broadcast(PlayerIndex);

	// Last player standing wins straight away, even in the middle of a turn.
	if (GetRemainingPlayerCount() <= 1)
	{
		const int32 Winner = GetLastPlayerStanding();
		if (Winner != INDEX_NONE)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Player %d is the last player standing."),
				Winner + 1
			);
		}

		EndGame();
		return true;
	}

	// An eliminated player can't finish their turn, so pass it on. During a minigame the turn is passed on
	// when the players are back on the board (HandleMinigameEnded), not while they are still playing.
	if (PlayerIndex == ActivePlayerIndex && CurrentPhase != ETurnPhase::PlayingMinigame)
	{
		EndTurn();
	}
	else if (CurrentPhase == ETurnPhase::ChoosingSwapPlayer)
	{
		OfferPositionSwap();
	}

	return true;
}

/**
 * A player left the game. During the match they forfeit: they are eliminated, so their turns are skipped,
 * the turn passes on if it was theirs, and the last player left wins. Before the first turn, the board
 * stops waiting for them, so the players who are here can start.
 * @param Player The controller of the player who is leaving. Its PlayerState is still valid during this call.
 */
void ATurnManager::HandlePlayerLeft(APlayerController* Player)
{
	if (!HasAuthority() || !Player)
	{
		return;
	}

	const AChaosCarnivalPlayerState* LeavingState = Player->GetPlayerState<AChaosCarnivalPlayerState>();
	const int32 Index = RegisteredPlayers.IndexOfByKey(Player);

	if (CurrentPhase == ETurnPhase::NotStarted)
	{
		// Someone who was only watching never had a seat.
		if (LeavingState && LeavingState->IsOnlyASpectator())
		{
			return;
		}

		if (Index != INDEX_NONE)
		{
			RegisteredPlayers.RemoveAt(Index);

			// Renumber the players after them, so the turn indices stay 0 to PlayerCount - 1.
			for (int32 Later = Index; Later < RegisteredPlayers.Num(); ++Later)
			{
				if (AChaosCarnivalPlayerState* PS = GetBoardPlayerState(Later))
				{
					PS->BoardPlayerIndex = Later;
				}
			}
		}

		RefreshTilePositions(StartTile);

		// The player was expected (registered or still on their way), so wait for one player fewer.
		PlayerCount = FMath::Max(1, PlayerCount - 1);
		UpdatePlayerStatuses();

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("TurnManager: a player left before the first turn. Playing with %d players, %d registered."),
			PlayerCount,
			RegisteredPlayers.Num()
		);

		if (RegisteredPlayers.Num() > 0 && RegisteredPlayers.Num() == PlayerCount)
		{
			StartTurn();
		}
		return;
	}

	// Not in the turn order: they were only watching.
	if (Index == INDEX_NONE)
	{
		return;
	}

	if (!isGameOver())
	{
		const FText Label = GetPlayerLabel(Index);
		UE_LOG(LogTemp, Warning, TEXT("Player %d (%s) left the game."), Index + 1, *Label.ToString());

		ReportSabotage(nullptr, nullptr, FText::Format(LOCTEXT("PlayerLeft", "{0} left the game."), Label));

		// A player who was already knocked out stays out; everyone else forfeits the same way.
		if (!IsPlayerEliminated(Index))
		{
			EliminatePlayer(Index);
		}
	}

	// Keep the seat, so the other players' turn indices don't change, but stop talking to the leaving controller.
	RegisteredPlayers[Index] = nullptr;
	if (LeavingState && CurrentPhase != ETurnPhase::PlayingMinigame)
	{
		RefreshTilePositions(LeavingState->CurrentTile);
	}
}

/**
 * @return The only player left in the match, or INDEX_NONE (-1) while more than one player remains.
 */
int32 ATurnManager::GetLastPlayerStanding() const
{
	if (GetRemainingPlayerCount() != 1)
	{
		return INDEX_NONE;
	}

	for (int32 PlayerIndex = 0; PlayerIndex < PlayerCount; PlayerIndex++)
	{
		if (!IsPlayerEliminated(PlayerIndex))
		{
			return PlayerIndex;
		}
	}

	return INDEX_NONE;
}

/**
 * @param PlayerIndex The player's turn index
 * @return The player's PlayerState, or null if no player has registered with this index
 */
AChaosCarnivalPlayerState* ATurnManager::GetBoardPlayerState(int32 PlayerIndex) const
{
	const APlayerController* PlayerController = RegisteredPlayers.IsValidIndex(PlayerIndex)
		? RegisteredPlayers[PlayerIndex].Get()
		: nullptr;

	return IsValid(PlayerController) ? PlayerController->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
}

/** Binds health death notifications for a player and handles an already-dead player. */
void ATurnManager::RegisterPlayerState(AChaosCarnivalPlayerState* PlayerState)
{
	UHealthComponent* Health = PlayerState ? PlayerState->GetHealthComponent() : nullptr;
	if (!Health)
	{
		return;
	}

	Health->OnDied.AddUniqueDynamic(this, &ATurnManager::HandlePlayerDied);
	if (Health->IsDead())
	{
		HandlePlayerDied(PlayerState);
	}
}

void ATurnManager::AssignCharacter(AChaosCarnivalPlayerState* PlayerState) const
{
	const int32 CharacterCount = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters.Num();
	if (!PlayerState || CharacterCount == 0)
	{
		return;
	}

	TArray<int32> Taken;
	for (const APlayerController* Other : RegisteredPlayers)
	{
		const AChaosCarnivalPlayerState* OtherState =
			IsValid(Other) ? Other->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
		if (OtherState && OtherState != PlayerState)
		{
			Taken.Add(OtherState->GetCharacterIndex());
		}
	}

	// A character from the lobby is kept, even a secret one.
	const int32 Current = PlayerState->GetCharacterIndex();
	if (Current >= 0 && Current < CharacterCount && !Taken.Contains(Current))
	{
		return;
	}

	// Secret characters are never given out at random.
	const TArray<int32> Open = UChaosCarnivalSettings::GetOpenCharacters();
	TArray<int32> Free;
	for (const int32 Character : Open)
	{
		if (!Taken.Contains(Character))
		{
			Free.Add(Character);
		}
	}
	PlayerState->SetCharacterIndex(Free.Num() > 0 ? Free[FMath::RandHelper(Free.Num())]
		: Open.Num() > 0 ? Open[FMath::RandHelper(Open.Num())]
		: FMath::RandHelper(CharacterCount));
}

/**
 * Called when a player's health reaches zero. Removes them from the match.
 * @param DeadActor The PlayerState that owns the HealthComponent that died
 */
void ATurnManager::HandlePlayerDied(AActor* DeadActor)
{
	if (!HasAuthority())
	{
		return;
	}

	// RegisterPlayer gives every player their turn index.
	const AChaosCarnivalPlayerState* PlayerState = Cast<AChaosCarnivalPlayerState>(DeadActor);
	const int32 PlayerIndex = PlayerState ? PlayerState->BoardPlayerIndex : INDEX_NONE;
	if (PlayerIndex == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurnManager: %s died but is not a player in the match."), *GetNameSafe(DeadActor));
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("Player %d lost all health."), PlayerIndex + 1);
	EliminatePlayer(PlayerIndex);
}

void ATurnManager::RegisterPlayer(APlayerController* NewPlayer)
{
	// BeginPlay registers initial controllers after the slot machine is connected.
	if (!HasActorBegunPlay()) return;

	if (GetNetMode() == NM_Client || !HasAuthority() || !IsValid(NewPlayer) ||
		!IsValid(StartTile))
	{
		if (GetNetMode() != NM_Client && !IsValid(StartTile))
		{
			UE_LOG(LogTemp, Error, TEXT("TurnManager: assign Board > Start Tile before registering players."));
		}
		return;
	}

	if (RegisteredPlayers.Contains(NewPlayer) ||
		RegisteredPlayers.Num() >= GetPlayerCount())
	{
		return;
	}

	AChaosCarnivalPlayerState* PS =
		NewPlayer->GetPlayerState<AChaosCarnivalPlayerState>();

	if (!PS || !IsValid(NewPlayer->GetPawn()))
	{
		UE_LOG(LogTemp, Warning, TEXT("TurnManager: %s needs a ChaosCarnivalPlayerState and a spawned pawn."), *NewPlayer->GetName());
		return;
	}

	const int32 Index = RegisteredPlayers.Num();

	if (APawn* Pawn = NewPlayer->GetPawn())
	{
		Pawn->SetReplicates(true);
		// Keep board pawns on every machine while players are away in a minigame level, far from the board.
		// Otherwise clients drop and recreate them, which resets their board camera to the pawn's current facing.
		Pawn->bAlwaysRelevant = true;
		// The board component replicates a timed route instead of CharacterMovement snapshots.
		Pawn->SetReplicateMovement(false);
		if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
		{
			// Board positions are controlled by the server, including height above each tile.
			Movement->DisableMovement();
		}
		if (!Pawn->SetActorLocation(
			GetTileStandingLocation(StartTile, Index),
			false,
			nullptr,
			ETeleportType::TeleportPhysics
		))
		{
			UE_LOG(LogTemp, Error, TEXT("TurnManager: could not place %s on StartTile."), *Pawn->GetName());
			return;
		}
		UBoardPawnMovementComponent* BoardMovement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
		if (!BoardMovement)
		{
			BoardMovement = NewObject<UBoardPawnMovementComponent>(Pawn);
			BoardMovement->RegisterComponent();
		}
		BoardMovement->StopTravel(false);
	}

	RegisteredPlayers.Add(NewPlayer);
	PS->BoardPlayerIndex = Index;
	PS->CurrentTile = StartTile;
	RefreshTilePositions(StartTile);
	PS->PreviousTile = nullptr;
	AssignCharacter(PS);
	RegisterPlayerState(PS);
	UpdatePlayerStatuses();

	UE_LOG(LogTemp, Log, TEXT("Registered board player %d as %s"), Index + 1, *PS->GetCharacterName().ToString());

	if (RegisteredPlayers.Num() == GetPlayerCount() &&
		GetCurrentPhase() == ETurnPhase::NotStarted)
	{
		StartTurn();
	}
}

#undef LOCTEXT_NAMESPACE
