#include "MinigameManager.h"
#include "Audio/GameSounds.h"
#include "UI/ResultWidget.h"
#include "Settings/ChaosCarnivalSettings.h"

#include "Minigames/MinigameBase.h"
#include "Minigames/SafeCracking/SafeRaceTypes.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/Health/HealthComponent.h"
#include "Results/MatchWinnerLibrary.h"
#include "UI/TentCurtain/TentCurtainComponent.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
	TArray<AChaosCarnivalPlayerState*> ToPlayerList(const TArray<TObjectPtr<AChaosCarnivalPlayerState>>& Players)
	{
		TArray<AChaosCarnivalPlayerState*> List;
		for (AChaosCarnivalPlayerState* Player : Players)
		{
			// IsValid also skips a player who left: their PlayerState is destroyed, but not cleared until garbage collection.
			if (IsValid(Player))
			{
				List.Add(Player);
			}
		}
		return List;
	}
}

AMinigameManager::AMinigameManager()
{
	PrimaryActorTick.bCanEverTick = false;

	// Tells every player's machine which minigame level to load.
	bReplicates = true;
	bAlwaysRelevant = true;

	Curtain = CreateDefaultSubobject<UTentCurtainComponent>(TEXT("Curtain"));
}

void AMinigameManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AMinigameManager, LoadedLevel);
	DOREPLIFETIME(AMinigameManager, ReadyPlayers);
	DOREPLIFETIME(AMinigameManager, ReadyUpPlayerCount);
}

/**
 * Picks a random minigame that hasn't been played yet and starts loading its level.
 * @return True if a minigame is loading
 */
bool AMinigameManager::StartRandomMinigame()
{
	// Only the server moves players around.
	if (!HasAuthority())
	{
		return false;
	}

	if (IsPlayingMinigame())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: A minigame is already running.")
		);

		return false;
	}

	AChaosCarnivalPlayerState* UnopposedPlayer = nullptr;
	const int32 PlayerCount = UMatchWinnerLibrary::GetMinigamePlayers(this, &UnopposedPlayer).Num();
	if (PlayerCount == 0 || UnopposedPlayer)
	{
		UE_LOG(LogTemp, Log, TEXT("Skipping minigame this round. Eligible player count is %d."), PlayerCount);
		return false;
	}

	// Pick a minigame that hasn't been played yet in this cycle.
	const TSoftObjectPtr<UWorld> Level = TakeNextMinigameLevel(PlayerCount);

	if (Level.IsNull())
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame start rejected: No minigame levels are set on the MinigameManager.")
		);

		return false;
	}

	// Load the minigame into the board world, far away from the board. Every player's machine loads it under the
	// same name, so the minigame's actors can be sent to them.
	FLoadedMinigameLevel LevelToLoad;
	LevelToLoad.Level = Level;
	LevelToLoad.InstanceName = FString::Printf(TEXT("%s_Minigame%d"), *Level.GetAssetName(), ++LoadedLevelCount);
	LevelToLoad.Location = MinigameLocation;

	bool bLoading = false;
	MinigameLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		this,
		Level,
		MinigameLocation,
		FRotator::ZeroRotator,
		bLoading,
		LevelToLoad.InstanceName
	);

	if (!bLoading || !MinigameLevel)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Minigame start failed: Could not load %s."),
			*Level.ToString()
		);

		MinigameLevel = nullptr;
		return false;
	}

	MinigameLevel->OnLevelShown.AddDynamic(this, &AMinigameManager::HandleMinigameLevelShown);

	// The players' machines load the same level when this reaches them.
	LoadedLevel = LevelToLoad;
	ForceNetUpdate();

	// The curtain closes while the level loads. The minigame's name goes on it once the level is in.
	Curtain->Close(FText::GetEmpty());

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Loading minigame %s."),
		*Level.GetAssetName()
	);

	return true;
}

/**
 * Takes a random minigame off the list of minigames not played yet. When every minigame has been played,
 * the list is filled with all of them again. A picked minigame stays off the list even if its level fails
 * to load, so a broken level is not picked over and over.
 * @return The minigame level, or a null pointer if no minigame levels are set
 */
TSoftObjectPtr<UWorld> AMinigameManager::TakeNextMinigameLevel(int32 PlayerCount)
{
	const auto& Override = GetDefault<UChaosCarnivalSettings>()->MinigameLevelOverride;
	if (!Override.IsNull())
	{
		return Override;
	}

	// Each safe racer needs an opponent and a station.
	static const FSoftObjectPath SafeRace(TEXT("/Game/Minigames/SafeCracking/L_SafeCracking.L_SafeCracking"));
	auto IsUnavailable = [PlayerCount](const TSoftObjectPtr<UWorld>& Level)
	{
		return Level.IsNull() || (!SafeRules::SupportsPlayerCount(PlayerCount) && Level.ToSoftObjectPath() == SafeRace);
	};
	RemainingMinigameLevels.RemoveAll(IsUnavailable);
	if (RemainingMinigameLevels.IsEmpty())
	{
		// Every minigame has been played (or none has yet), so all of them can be picked again.
		// Empty entries in the list are skipped.
		RemainingMinigameLevels = MinigameLevels;
		RemainingMinigameLevels.RemoveAll(IsUnavailable);

		if (RemainingMinigameLevels.IsEmpty())
		{
			return nullptr;
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Minigame list filled with all %d minigames."),
			RemainingMinigameLevels.Num()
		);
	}

	const int32 Index = FMath::RandRange(0, RemainingMinigameLevels.Num() - 1);
	const TSoftObjectPtr<UWorld> Level = RemainingMinigameLevels[Index];
	RemainingMinigameLevels.RemoveAt(Index);

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Picked minigame %s. %d left before the list is filled again."),
		*Level.GetAssetName(),
		RemainingMinigameLevels.Num()
	);

	return Level;
}

/**
 * Called when the minigame level has loaded on the server. Waits for the players' machines to load it too,
 * so nobody loses time off the minigame's clock while their copy is still loading.
 */
void AMinigameManager::HandleMinigameLevelShown()
{
	ClientLoadStartTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().SetTimer(ClientLoadTimer, this, &AMinigameManager::StartWhenClientsLoaded, 0.1f, true);
}

/**
 * Starts the minigame once every player's machine has the level loaded, or once MaxClientLoadWait has passed.
 */
void AMinigameManager::StartWhenClientsLoaded()
{
	const bool bTimedOut = GetWorld()->GetTimeSeconds() - ClientLoadStartTime >= MaxClientLoadWait;

	if (!HaveClientsLoadedMinigame() && !bTimedOut)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(ClientLoadTimer);

	if (bTimedOut)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Not every player loaded the minigame level within %.0f seconds. Starting anyway."),
			MaxClientLoadWait
		);
	}

	// The ready-up screen goes on top of the closed curtain. A level that loads faster than the curtain closes
	// would otherwise flash it up over the board.
	Curtain->WhenClosed(FSimpleDelegate::CreateUObject(this, &AMinigameManager::BeginReadyUp));
}

/**
 * Opens the ready-up screen on every player's machine. The minigame starts once every player is ready.
 */
void AMinigameManager::BeginReadyUp()
{
	// The minigame was unloaded while the curtain closed.
	if (!MinigameLevel)
	{
		return;
	}

	AMinigameBase* ReadyUpMinigame = FindMinigameInLevel();

	// StartLoadedMinigame reports a level without a minigame and sends the players back to the board.
	if (!ReadyUpMinigame)
	{
		StartLoadedMinigame();
		return;
	}

	ReadyPlayers.Reset();
	ReadyUpPlayerCount = UMatchWinnerLibrary::GetMinigamePlayers(this).Num();
	if (ReadyUpPlayerCount == 0)
	{
		ReturnPlayersToBoard();
		return;
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Waiting for %d players to ready up for %s."),
		ReadyUpPlayerCount,
		*ReadyUpMinigame->GetMinigameName().ToString()
	);

	ForceNetUpdate();

	// OnRep only runs on clients, so the server (the host's screen) updates itself.
	OnRep_ReadyUp();
}

/**
 * Marks the player as ready, and starts the minigame once every player is.
 * @param Player The player who is ready
 */
void AMinigameManager::SetPlayerReady(AChaosCarnivalPlayerState* Player)
{
	if (!HasAuthority() || !IsWaitingForReady() || ReadyPlayers.Contains(Player)
		|| !UMatchWinnerLibrary::GetMinigamePlayers(this).Contains(Player))
	{
		return;
	}

	ReadyPlayers.Add(Player);
	ForceNetUpdate();
	OnRep_ReadyUp();

	if (ReadyPlayers.Num() >= ReadyUpPlayerCount)
	{
		FinishReadyUp();
	}
}

/**
 * Takes a player who left the game out of the ready-up and the minigame, and removes their parked board pawn.
 * Anyone who watched them watches another player still in the minigame.
 * @param Player The player who is leaving. Still in the GameState's player list during this call.
 */
void AMinigameManager::HandlePlayerLeft(AChaosCarnivalPlayerState* Player)
{
	if (!HasAuthority() || !Player)
	{
		return;
	}

	StartingPlayers.Remove(Player);

	// Their board pawn is parked, hidden, while they are away. Nobody will come back for it.
	for (int32 Index = BoardPlayers.Num() - 1; Index >= 0; --Index)
	{
		if (BoardPlayers[Index].Player == Player)
		{
			if (APawn* BoardPawn = BoardPlayers[Index].BoardPawn)
			{
				BoardPawn->Destroy();
			}
			BoardPlayers.RemoveAt(Index);
		}
	}

	// A watcher who leaves needs nothing back. Whoever watched the leaving player now watches someone still playing.
	Watchers.RemoveAll([Player](const APlayerController* Watcher)
	{
		return !IsValid(Watcher) || Watcher->PlayerState == Player;
	});
	PointWatchersAtMinigame();

	if (IsWaitingForReady())
	{
		ReadyPlayers.Remove(Player);

		// The leaving player is still in the player list until their PlayerState is destroyed, so leave them out.
		ReadyUpPlayerCount = UMatchWinnerLibrary::GetMinigamePlayers(this).FilterByPredicate(
			[Player](const AChaosCarnivalPlayerState* Other) { return Other != Player; }).Num();

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s left during the ready-up. %d/%d players ready."),
			*Player->GetPlayerName(),
			ReadyPlayers.Num(),
			ReadyUpPlayerCount
		);

		ForceNetUpdate();
		OnRep_ReadyUp();

		// Start on the next frame, once the leaving player is gone from the player list, so they aren't moved in.
		if (ReadyUpPlayerCount == 0)
		{
			GetWorldTimerManager().SetTimerForNextTick(this, &AMinigameManager::ReturnPlayersToBoard);
		}
		else if (ReadyPlayers.Num() >= ReadyUpPlayerCount)
		{
			GetWorldTimerManager().SetTimerForNextTick(this, &AMinigameManager::FinishReadyUpIfEveryoneReady);
		}
	}

	if (CurrentMinigame)
	{
		CurrentMinigame->RemovePlayer(Player);
	}
}

void AMinigameManager::FinishReadyUpIfEveryoneReady()
{
	if (IsWaitingForReady() && ReadyPlayers.Num() >= ReadyUpPlayerCount)
	{
		FinishReadyUp();
	}
}

/**
 * Closes the ready-up screen and starts the minigame.
 */
void AMinigameManager::FinishReadyUp()
{
	ReadyUpPlayerCount = 0;
	ReadyPlayers.Reset();
	ForceNetUpdate();
	OnRep_ReadyUp();

	StartLoadedMinigame();
}

/**
 * Tells this machine's ready-up widget to show the new state.
 */
void AMinigameManager::OnRep_ReadyUp()
{
	OnReadyUpChanged.Broadcast();
}

/**
 * @return True once every other player's machine has the minigame level loaded and visible.
 * Until then the server can't send them the minigame's actors or their minigame pawn.
 */
bool AMinigameManager::HaveClientsLoadedMinigame() const
{
	const ULevel* Level = MinigameLevel ? MinigameLevel->GetLoadedLevel() : nullptr;
	const UWorld* World = GetWorld();

	if (!Level || !World)
	{
		return false;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();

		// The host's own machine is the server, which has already loaded the level.
		if (!Controller || Controller->IsLocalController())
		{
			continue;
		}

		const UNetConnection* Connection = Controller->GetNetConnection();
		if (Connection && !Connection->ClientHasInitializedLevel(Level))
		{
			return false;
		}
	}

	return true;
}

/**
 * Finds the minigame in the loaded level and starts it behind the curtain.
 */
void AMinigameManager::StartLoadedMinigame()
{
	CurrentMinigame = FindMinigameInLevel();
	if (!CurrentMinigame)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Minigame start failed: The minigame level has no minigame actor (a subclass of MinigameBase).")
		);

		ReturnPlayersToBoard();
		return;
	}

	StartMinigameBehindCurtain(UMatchWinnerLibrary::GetMinigamePlayers(this));
}

/**
 * Puts the minigame's name on the curtain, and moves the players in once the curtain is closed.
 * @param Players The players to move into the minigame
 */
void AMinigameManager::StartMinigameBehindCurtain(const TArray<AChaosCarnivalPlayerState*>& Players)
{
	StartingPlayers.Reset();
	StartingPlayers.Append(Players);

	Curtain->Close(CurrentMinigame->GetMinigameName());
	Curtain->WhenClosed(FSimpleDelegate::CreateUObject(this, &AMinigameManager::MovePlayersInBehindCurtain));
}

/**
 * Moves the players into the minigame while nobody can see the jump, then leaves its name up for a moment.
 */
void AMinigameManager::MovePlayersInBehindCurtain()
{
	// The minigame was unloaded while the curtain closed.
	if (!CurrentMinigame)
	{
		return;
	}

	const TArray<AChaosCarnivalPlayerState*> Players = MovePlayersIntoMinigame(ToPlayerList(StartingPlayers));
	if (Players.IsEmpty())
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("Minigame start failed: No players could be moved into %s."),
			*CurrentMinigame->GetMinigameName().ToString()
		);

		ReturnPlayersToBoard();
		return;
	}

	StartingPlayers.Reset();
	StartingPlayers.Append(Players);

	// Still behind the curtain, so nobody sees their camera jump to the minigame.
	ShowMinigameToWatchers();

	if (NameHoldTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(CurtainTimer, this, &AMinigameManager::OpenCurtainOnMinigame, NameHoldTime, false);
	}
	else
	{
		OpenCurtainOnMinigame();
	}
}

void AMinigameManager::OpenCurtainOnMinigame()
{
	Curtain->Open(FSimpleDelegate::CreateUObject(this, &AMinigameManager::BeginMinigame));
}

/**
 * Starts the minigame and its clock, now the players can see it.
 */
void AMinigameManager::BeginMinigame()
{
	if (!CurrentMinigame)
	{
		return;
	}

	const TArray<AChaosCarnivalPlayerState*> Players = ToPlayerList(StartingPlayers);
	StartingPlayers.Reset();

	CurrentMinigame->OnFinished.AddDynamic(this, &AMinigameManager::HandleMinigameFinished);
	CurrentMinigame->StartMinigame(Players);
	OnMinigameStarted.Broadcast(CurrentMinigame);
}

/**
 * Called when the minigame finishes.
 * @param Minigame The minigame that finished
 */
void AMinigameManager::HandleMinigameFinished(AMinigameBase* Minigame)
{
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Minigame %s is over."),
		*Minigame->GetMinigameName().ToString()
	);

	// GiveRewards uses the same placement lookup, so tied players see the same payout.
	TArray<FMinigameStanding> Standings;
	for (const FMinigameResult& Result : Minigame->GetResults())
	{
		auto& Row = Standings.AddDefaulted_GetRef();
		Row.Placement = Result.Placement;
		Row.Reward = Minigame->GetRewardForPlacement(Result.Placement);
		if (IsValid(Result.Player))
		{
			Row.PlayerName = Result.Player->GetPlayerName();
			Row.CharacterIndex = Result.Player->GetCharacterIndex();
		}
		else
		{
			Row.PlayerName = TEXT("Unknown player");
		}
	}
	MulticastSetStandings(Standings);
	GiveRewards(*Minigame);

	// Leave the end of the minigame on screen for a moment, then close the curtain and go back behind it.
	// Never sooner than the next frame, so the minigame has finished its own finish logic first.
	if (FinishHoldTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(CurtainTimer, this, &AMinigameManager::CloseCurtainForBoard, FinishHoldTime, false);
	}
	else
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AMinigameManager::CloseCurtainForBoard);
	}
}

void AMinigameManager::MulticastSetStandings_Implementation(const TArray<FMinigameStanding>& Standings)
{
	for (UResultWidget* Widget : StandingsWidgets)
	{
		Widget->RemoveFromParent();
	}
	StandingsWidgets.Reset();
	if (Standings.IsEmpty()) return;

	// A cheer from the winner, and the crowd.
	const UGameSounds& Sounds = UGameSounds::Get();
	UGameSounds::Play(this, Sounds.Win);
	UGameSounds::Play(this, Sounds.Applause);

	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		if (!Controller || !Controller->GetLocalPlayer()) continue;
		auto* Widget = CreateWidget<UResultWidget>(Controller, UResultWidget::StaticClass());
		if (!Widget) continue;
		Widget->SetStandings(Standings);
		// Show one full-viewport result above the player and minigame HUDs.
		constexpr int32 ResultsZOrder = 200;
		Widget->AddToViewport(ResultsZOrder);
		StandingsWidgets.Add(Widget);
		break;
	}
}

void AMinigameManager::CloseCurtainForBoard()
{
	MulticastSetStandings({});
	Curtain->Close(FText::GetEmpty());
	Curtain->WhenClosed(FSimpleDelegate::CreateUObject(this, &AMinigameManager::ReturnPlayersToBoard));
}

/**
 * Gives each player the reward for their placement. Tied players get the same reward.
 * @param Minigame The minigame that finished
 */
void AMinigameManager::GiveRewards(const AMinigameBase& Minigame)
{
	for (const FMinigameResult& Result : Minigame.GetResults())
	{
		AChaosCarnivalPlayerState* Player = Result.Player;
		if (!Player)
		{
			continue;
		}

		const FMinigameReward Reward = Minigame.GetRewardForPlacement(Result.Placement);

		if (UTicketComponent* Tickets = Player->GetTicketComponent())
		{
			Tickets->AddTickets(Reward.Tickets);
		}

		if (UJokerCardComponent* JokerCards = Player->GetJokerCardComponent())
		{
			JokerCards->AddJokerCards(Reward.JokerCards);
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s placed %d and got %d Tickets and %d Joker Cards."),
			*Player->GetPlayerName(),
			Result.Placement,
			Reward.Tickets,
			Reward.JokerCards
		);
	}
}

/**
 * Gives each player a minigame pawn at their spawn point and has them control it.
 * @param Players The players to move
 * @return The players that were moved
 */
TArray<AChaosCarnivalPlayerState*> AMinigameManager::MovePlayersIntoMinigame(const TArray<AChaosCarnivalPlayerState*>& Players)
{
	TArray<AChaosCarnivalPlayerState*> MovedPlayers;

	UWorld* World = GetWorld();
	AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	if (!World || !CurrentMinigame)
	{
		return MovedPlayers;
	}

	for (AChaosCarnivalPlayerState* Player : Players)
	{
		APlayerController* Controller = Player->GetPlayerController();
		if (!Controller)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("%s has no controller and stays on the board."),
				*Player->GetPlayerName()
			);

			continue;
		}

		// Use the minigame's pawn, or the GameMode's default pawn if it has none.
		TSubclassOf<APawn> PawnClass = CurrentMinigame->GetPawnClass();
		if (!PawnClass && GameMode)
		{
			PawnClass = GameMode->GetDefaultPawnClassForController(Controller);
		}

		if (!PawnClass)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("No pawn class for %s in the minigame."),
				*Player->GetPlayerName()
			);

			continue;
		}

		// Spawn the pawn in the minigame level, so it belongs to the minigame.
		FActorSpawnParameters SpawnParams;
		SpawnParams.OverrideLevel = MinigameLevel ? MinigameLevel->GetLoadedLevel() : nullptr;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

		APawn* Pawn = World->SpawnActor<APawn>(
			PawnClass,
			CurrentMinigame->GetSpawnTransform(MovedPlayers.Num()),
			SpawnParams
		);

		if (!Pawn)
		{
			continue;
		}

		// Save the board state before the player leaves their board pawn.
		SaveBoardPlayer(Player, Controller);

		MinigamePawns.Add(Pawn);
		Controller->Possess(Pawn);
		MovedPlayers.Add(Player);
	}

	LogBoardPlayers(TEXT("saved"));

	return MovedPlayers;
}

/**
 * Puts every player back in control of their board pawn where they left it, then unloads the minigame
 * and opens the curtain on the board. The listeners hear the minigame is over once it is open.
 */
void AMinigameManager::ReturnPlayersToBoard()
{
	// First, while the minigame pawns they look through are still there.
	ReturnWatchersToBoard();

	for (const FBoardPlayer& BoardPlayer : BoardPlayers)
	{
		APawn* BoardPawn = BoardPlayer.BoardPawn;
		if (BoardPawn)
		{
			// Undo the parking and put the pawn back exactly where it was.
			BoardPawn->SetActorTransform(BoardPlayer.BoardTransform, false, nullptr, ETeleportType::TeleportPhysics);
			BoardPawn->SetActorHiddenInGame(BoardPlayer.bWasHidden);
			BoardPawn->SetCanBeDamaged(BoardPlayer.bCouldBeDamaged);
		}

		APlayerController* Controller = BoardPlayer.Controller;
		if (!Controller)
		{
			continue;
		}

		if (BoardPawn)
		{
			Controller->Possess(BoardPawn);
		}
		else
		{
			// The player had no board pawn, so leave the minigame pawn.
			Controller->UnPossess();
		}
	}

	LogBoardPlayers(TEXT("restored"));
	BoardPlayers.Reset();

	for (APawn* Pawn : MinigamePawns)
	{
		if (Pawn)
		{
			Pawn->Destroy();
		}
	}

	UnloadMinigameLevel();

	Curtain->Open(FSimpleDelegate::CreateUObject(this, &AMinigameManager::FinishReturnToBoard));
}

void AMinigameManager::FinishReturnToBoard()
{
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("Players are back on the board.")
	);

	OnMinigameEnded.Broadcast();
}

/**
 * Saves the player's board state and parks their board pawn while they play the minigame.
 * The board pawn is not destroyed, so it keeps its place on the board and anything stored on it.
 * @param Player The player leaving the board
 * @param Controller The player's controller, still controlling the board pawn
 */
void AMinigameManager::SaveBoardPlayer(AChaosCarnivalPlayerState* Player, APlayerController* Controller)
{
	FBoardPlayer& BoardPlayer = BoardPlayers.AddDefaulted_GetRef();
	BoardPlayer.Player = Player;
	BoardPlayer.Controller = Controller;
	BoardPlayer.BoardPawn = Controller->GetPawn();

	APawn* BoardPawn = BoardPlayer.BoardPawn;
	if (!BoardPawn)
	{
		return;
	}

	BoardPlayer.BoardTransform = BoardPawn->GetActorTransform();
	BoardPlayer.bWasHidden = BoardPawn->IsHidden();
	BoardPlayer.bCouldBeDamaged = BoardPawn->CanBeDamaged();

	// Nobody is on the board during the minigame, so hide the pawn and keep it safe from board hazards.
	BoardPawn->SetActorHiddenInGame(true);
	BoardPawn->SetCanBeDamaged(false);
}

/**
 * Has every player who is not in the minigame watch it: eliminated players, players who joined after the first turn
 * and only watch, and players sitting this minigame out. Called behind the closed curtain, once the players are in.
 */
void AMinigameManager::ShowMinigameToWatchers()
{
	Watchers.Reset();

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		const bool bPlaying = BoardPlayers.ContainsByPredicate([Controller](const FBoardPlayer& BoardPlayer)
		{
			return BoardPlayer.Controller == Controller;
		});

		if (IsValid(Controller) && !bPlaying)
		{
			Watchers.Add(Controller);
		}
	}

	PointWatchersAtMinigame();
}

/**
 * Points every watcher's camera at the first player still in the minigame.
 * Set on the server: the engine sends the new camera to the watcher's machine, and the server then sends the watcher
 * what is around that player (AChaosCarnivalPlayerController::GetPlayerViewPoint).
 */
void AMinigameManager::PointWatchersAtMinigame()
{
	if (Watchers.IsEmpty())
	{
		return;
	}

	APawn* Watched = FindPawnToWatch();

	// Nobody is left in the minigame, so it is finishing. The watchers keep their view until the curtain closes.
	if (!Watched)
	{
		return;
	}

	for (APlayerController* Watcher : Watchers)
	{
		if (IsValid(Watcher))
		{
			Watcher->SetViewTarget(Watched);
		}
	}

	const APlayerState* WatchedPlayer = Watched->GetPlayerState();
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%d players watch the minigame through %s's camera."),
		Watchers.Num(),
		WatchedPlayer ? *WatchedPlayer->GetPlayerName() : *Watched->GetName()
	);
}

/**
 * Points every watcher's camera back at their own pawn. A player who only watches has no pawn: looking through their
 * own controller shows their spectator camera again. Called behind the closed curtain, before the minigame pawns go.
 */
void AMinigameManager::ReturnWatchersToBoard()
{
	for (APlayerController* Watcher : Watchers)
	{
		if (!IsValid(Watcher))
		{
			continue;
		}

		APawn* OwnPawn = Watcher->GetPawn();
		Watcher->SetViewTarget(OwnPawn ? static_cast<AActor*>(OwnPawn) : Watcher);
	}

	Watchers.Reset();
}

/**
 * @return The minigame pawn of the first player still in the minigame, in the order they were moved in,
 * or nullptr if nobody is left
 */
APawn* AMinigameManager::FindPawnToWatch() const
{
	for (const FBoardPlayer& BoardPlayer : BoardPlayers)
	{
		const APlayerController* Controller = BoardPlayer.Controller;
		APawn* Pawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;

		// Not a pawn going away with a player who is leaving.
		if (IsValid(Pawn) && !Pawn->IsActorBeingDestroyed() && MinigamePawns.Contains(Pawn))
		{
			return Pawn;
		}
	}

	return nullptr;
}

/**
 * Logs each player's Tickets, Joker Cards, health and board position.
 * @param When Describes when the log is made, e.g. "saved"
 */
void AMinigameManager::LogBoardPlayers(const TCHAR* When) const
{
	for (const FBoardPlayer& BoardPlayer : BoardPlayers)
	{
		const AChaosCarnivalPlayerState* Player = BoardPlayer.Player;
		if (!Player)
		{
			continue;
		}

		const UTicketComponent* Tickets = Player->GetTicketComponent();
		const UJokerCardComponent* JokerCards = Player->GetJokerCardComponent();
		const UHealthComponent* Health = Player->GetHealthComponent();

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Board state %s: %s has %d Tickets, %d Joker Cards, %d/%d health, at %s."),
			When,
			*Player->GetPlayerName(),
			Tickets ? Tickets->GetTickets() : 0,
			JokerCards ? JokerCards->GetJokerCards() : 0,
			Health ? Health->GetHealth() : 0,
			Health ? Health->GetMaxHealth() : 0,
			BoardPlayer.BoardPawn ? *BoardPlayer.BoardPawn->GetActorLocation().ToCompactString() : TEXT("no board pawn")
		);
	}
}

/**
 * @return The first minigame actor in the loaded minigame level, or nullptr if there is none
 */
AMinigameBase* AMinigameManager::FindMinigameInLevel() const
{
	const ULevel* Level = MinigameLevel ? MinigameLevel->GetLoadedLevel() : nullptr;
	if (!Level)
	{
		return nullptr;
	}

	for (AActor* Actor : Level->Actors)
	{
		if (AMinigameBase* Minigame = Cast<AMinigameBase>(Actor))
		{
			return Minigame;
		}
	}

	return nullptr;
}

/**
 * Unloads the minigame level and everything in it.
 */
void AMinigameManager::UnloadMinigameLevel()
{
	// Stop waiting for the players' machines, in case the minigame is unloaded before it started.
	GetWorldTimerManager().ClearTimer(ClientLoadTimer);
	GetWorldTimerManager().ClearTimer(CurtainTimer);
	StartingPlayers.Reset();

	// Close the ready-up screen, in case the minigame is unloaded before everyone was ready.
	if (IsWaitingForReady())
	{
		ReadyUpPlayerCount = 0;
		ReadyPlayers.Reset();
		OnRep_ReadyUp();
	}

	if (CurrentMinigame)
	{
		CurrentMinigame->OnFinished.RemoveAll(this);
	}

	if (MinigameLevel)
	{
		MinigameLevel->OnLevelShown.RemoveAll(this);
		MinigameLevel->SetIsRequestingUnloadAndRemoval(true);
	}

	MinigameLevel = nullptr;
	CurrentMinigame = nullptr;
	MinigamePawns.Reset();

	// The players' machines unload their copy too.
	if (HasAuthority())
	{
		LoadedLevel = FLoadedMinigameLevel();
		ForceNetUpdate();
	}
}

/**
 * Loads or unloads the minigame level on a player's machine, to match the server.
 * Under the server's name, so the minigame's actors and the players' minigame pawns can be sent to this machine.
 */
void AMinigameManager::OnRep_LoadedLevel()
{
	// The server loads and unloads its own copy.
	if (HasAuthority())
	{
		return;
	}

	if (MinigameLevel)
	{
		MinigameLevel->SetIsRequestingUnloadAndRemoval(true);
		MinigameLevel = nullptr;
	}

	if (LoadedLevel.Level.IsNull())
	{
		return;
	}

	bool bLoading = false;
	MinigameLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		this,
		LoadedLevel.Level,
		LoadedLevel.Location,
		FRotator::ZeroRotator,
		bLoading,
		LoadedLevel.InstanceName
	);

	if (!bLoading || !MinigameLevel)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not load minigame %s on this machine."), *LoadedLevel.Level.ToString());
		MinigameLevel = nullptr;
	}
	else
	{
		// The ready count can arrive before this client's streamed level is visible.
		MinigameLevel->OnLevelShown.AddDynamic(this, &AMinigameManager::OnRep_ReadyUp);
	}
}
