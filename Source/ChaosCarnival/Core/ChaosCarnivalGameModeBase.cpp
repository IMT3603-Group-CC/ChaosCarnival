#include "ChaosCarnivalGameModeBase.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "UI/ChaosCarnivalHUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Core/ChaosCarnivalGameState.h"
#include "UObject/ConstructorHelpers.h"
#include "EngineUtils.h"
#include "Movement/BoardPawnMovementComponent.h"

#include "TurnSystem/TurnManager.h"
#include "Minigames/MinigameManager.h"
#include "Multiplayer/LanSessionSubsystem.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_EDITOR
#include "Editor.h"
#include "Settings/LevelEditorPlaySettings.h"
#endif

const TCHAR* AChaosCarnivalGameModeBase::PlayersOptionKey = TEXT("Players");
const TCHAR* AChaosCarnivalGameModeBase::RoundsOptionKey = TEXT("Rounds");


AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	HUDClass = AChaosCarnivalHUD::StaticClass();
	PlayerStateClass = AChaosCarnivalPlayerState::StaticClass();

	PlayerControllerClass = AChaosCarnivalPlayerController::StaticClass();
	GameStateClass = AChaosCarnivalGameState::StaticClass();

	static ConstructorHelpers::FClassFinder<APawn> PlayerBP(
		TEXT("/Game/ChaosCarnavial/Blueprints/BP_CCplayer")
	);

	if (PlayerBP.Succeeded())
	{
		DefaultPawnClass = PlayerBP.Class;
	}
}

/**
 * @brief Reads the player count from the launch options.
 * The player selection menu opens the board level with the option "Players=N".
 * When the option is missing, "-Players=N" on the command line is used instead.
 * Direct editor play uses the session's player count. Other launches keep the level default.
 * The lobby adds "Rounds=N" the same way, with the number of rounds the host chose; "-Rounds=N" works too.
 */
void AChaosCarnivalGameModeBase::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	if (UGameplayStatics::HasOption(Options, PlayersOptionKey))
	{
		RequestedPlayerCount = UGameplayStatics::GetIntOption(Options, PlayersOptionKey, INDEX_NONE);
	}
	else
	{
		int32 CommandLineCount = INDEX_NONE;
		if (FParse::Value(FCommandLine::Get(), TEXT("-Players="), CommandLineCount))
		{
			RequestedPlayerCount = CommandLineCount;
		}
	}

	if (UGameplayStatics::HasOption(Options, RoundsOptionKey))
	{
		RequestedRoundCount = UGameplayStatics::GetIntOption(Options, RoundsOptionKey, INDEX_NONE);
	}
	else
	{
		int32 CommandLineRounds = INDEX_NONE;
		if (FParse::Value(FCommandLine::Get(), TEXT("-Rounds="), CommandLineRounds))
		{
			RequestedRoundCount = CommandLineRounds;
		}
	}

#if WITH_EDITOR
	if (RequestedPlayerCount == INDEX_NONE && GetWorld()->WorldType == EWorldType::PIE)
	{
		const ULevelEditorPlaySettings* Settings = GetDefault<ULevelEditorPlaySettings>();
		if (GEditor)
		{
			const auto Session = GEditor->GetPlayInEditorSessionInfo();
			if (Session.IsSet() && Session->OriginalRequestParams.EditorPlaySettings)
			{
				Settings = Session->OriginalRequestParams.EditorPlaySettings.Get();
			}
		}
		Settings->GetPlayNumberOfClients(RequestedPlayerCount);
		RequestedPlayerCount = GetNetMode() == NM_Standalone ? 1 : FMath::Clamp(RequestedPlayerCount, 1, 4);
	}
#endif

	if (RequestedPlayerCount != INDEX_NONE)
	{
		UE_LOG(LogTemp, Log, TEXT("GameMode: requested player count is %d."), RequestedPlayerCount);
	}
	if (RequestedRoundCount != INDEX_NONE)
	{
		UE_LOG(LogTemp, Log, TEXT("GameMode: requested round count is %d."), RequestedRoundCount);
	}
}

/**
 * @brief Turns away players once the game has as many players as it was started with.
 * Only when a player count was given (a LAN game, or the player selection menu), so testing in the editor is unaffected.
 * Once the first turn has started, nobody is turned away: a new player only watches (HandleStartingNewPlayer).
 */
void AChaosCarnivalGameModeBase::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);

	if (ErrorMessage.IsEmpty() && RequestedPlayerCount != INDEX_NONE && !HasMatchStarted()
		&& GetNumPlayers() >= RequestedPlayerCount)
	{
		ErrorMessage = TEXT("The game is full.");
	}
}

FString AChaosCarnivalGameModeBase::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
	const FString& Options, const FString& Portal)
{
	const FString ErrorMessage = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	if (!ErrorMessage.IsEmpty())
	{
		return ErrorMessage;
	}

	// Unreal fills ?Name= with the network account name. Only ?PlayerName= is player-selected.
	FString PlayerName = UGameplayStatics::ParseOption(Options, ULanSessionSubsystem::PlayerNameOption)
		.TrimStartAndEnd()
		.Left(ULanSessionSubsystem::MaxNameLength);
	const int32 PlayerNumber = NextPlayerNumber++;
	if (PlayerName.IsEmpty())
	{
		PlayerName = FString::Printf(TEXT("%s %d"), *PlayerNamePrefix, PlayerNumber);
	}
	ChangeName(NewPlayerController, PlayerName, false);
	return ErrorMessage;
}

/**
 * @brief Takes the leaving player out of the turn order and out of any minigame, so nobody waits for them.
 * The engine has already removed their pawn. Their PlayerState is destroyed after this returns.
 * @param Exiting The controller of the player who is leaving.
 */
void AChaosCarnivalGameModeBase::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	// Every controller is removed when the world shuts down; that is not a player leaving the match.
	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	APlayerController* LeavingPlayer = Cast<APlayerController>(Exiting);
	if (!LeavingPlayer)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("GameMode: %s left the game."),
		LeavingPlayer->PlayerState ? *LeavingPlayer->PlayerState->GetPlayerName() : *LeavingPlayer->GetName());

	if (AMinigameManager* Minigames = Cast<AMinigameManager>(
		UGameplayStatics::GetActorOfClass(this, AMinigameManager::StaticClass())))
	{
		Minigames->HandlePlayerLeft(LeavingPlayer->GetPlayerState<AChaosCarnivalPlayerState>());
	}

	if (ATurnManager* Manager = FindTurnManager())
	{
		Manager->HandlePlayerLeft(LeavingPlayer);
	}
}

/**
 * @brief Registers each starting player with the TurnManager, if one is in the level.
 * A player who joins once the first turn has started, or when every board seat is taken, only watches:
 * no pawn, no turns, and they are left out of minigames and the results.
 * @param NewPlayer The controller of the player who is starting.
 */
void AChaosCarnivalGameModeBase::HandleStartingNewPlayer_Implementation(
	APlayerController* NewPlayer)
{
	if (!HasRoomForBoardPawn(NewPlayer) || HasMatchStarted())
	{
		UE_LOG(LogTemp, Log, TEXT("GameMode: %s joins as a spectator."), *GetNameSafe(NewPlayer));
		NewPlayer->StartSpectatingOnly();
		return;
	}
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);

	if (ATurnManager* Manager = FindTurnManager())
	{
		Manager->RegisterPlayer(NewPlayer);
	}
}

ATurnManager* AChaosCarnivalGameModeBase::FindTurnManager() const
{
	return Cast<ATurnManager>(UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass()));
}

bool AChaosCarnivalGameModeBase::HasMatchStarted() const
{
	const ATurnManager* Manager = FindTurnManager();
	return Manager && Manager->HasMatchStarted();
}

bool AChaosCarnivalGameModeBase::HasRoomForBoardPawn(AController* Player) const
{
	const ATurnManager* Manager = FindTurnManager();
	if (!Manager) return true;
	const int32 Limit = RequestedPlayerCount == INDEX_NONE
		? Manager->GetPlayerCount() : FMath::Clamp(RequestedPlayerCount, 1, 4);
	int32 Occupied = 0;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && DefaultPawnClass && It->IsA(DefaultPawnClass) && It->GetController() != Player)
		{
			++Occupied;
		}
	}
	return Occupied < Limit;
}

APawn* AChaosCarnivalGameModeBase::SpawnDefaultPawnAtTransform_Implementation(
	AController* NewPlayer, const FTransform& SpawnTransform)
{
	if (!HasRoomForBoardPawn(NewPlayer)) return nullptr;
	APawn* Pawn = Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	if (Pawn && UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass()))
	{
		UBoardPawnMovementComponent* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>();
		if (!Movement)
		{
			Movement = NewObject<UBoardPawnMovementComponent>(Pawn);
			Movement->RegisterComponent();
		}
		Movement->StopTravel(false);
	}
	return Pawn;
}
