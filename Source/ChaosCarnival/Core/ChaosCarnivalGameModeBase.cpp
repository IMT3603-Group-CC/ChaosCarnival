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
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_EDITOR
#include "Editor.h"
#include "Settings/LevelEditorPlaySettings.h"
#endif

const TCHAR* AChaosCarnivalGameModeBase::PlayersOptionKey = TEXT("Players");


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
}

/**
 * @brief Turns away players once the game has as many players as it was started with.
 * Only when a player count was given (a LAN game, or the player selection menu), so testing in the editor is unaffected.
 */
void AChaosCarnivalGameModeBase::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);

	if (ErrorMessage.IsEmpty() && RequestedPlayerCount != INDEX_NONE && GetNumPlayers() >= RequestedPlayerCount)
	{
		ErrorMessage = TEXT("The game is full.");
	}
}

/**
 * @brief Gives each joining player a default name like "Player 1", "Player 2".
 * The name is stored on the PlayerState, which replicates it to every client.
 * Can later be replaced by a name chosen in a lobby.
 * @param NewPlayer The controller of the player who joined.
 */
void AChaosCarnivalGameModeBase::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (NewPlayer && NewPlayer->PlayerState)
	{
		NewPlayer->PlayerState->SetPlayerName(
			FString::Printf(TEXT("%s %d"), *PlayerNamePrefix, NextPlayerNumber++));
	}
}

/**
 * @brief Registers each starting player with the TurnManager, if one is in the level.
 * @param NewPlayer The controller of the player who is starting.
 */
void AChaosCarnivalGameModeBase::HandleStartingNewPlayer_Implementation(
	APlayerController* NewPlayer)
{
	if (!HasRoomForBoardPawn(NewPlayer))
	{
		NewPlayer->StartSpectatingOnly();
		return;
	}
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);

	ATurnManager* Manager = Cast<ATurnManager>(
		UGameplayStatics::GetActorOfClass(
			this,
			ATurnManager::StaticClass()
		)
	);

	if (Manager)
	{
		Manager->RegisterPlayer(NewPlayer);
	}
}

bool AChaosCarnivalGameModeBase::HasRoomForBoardPawn(AController* Player) const
{
	const ATurnManager* Manager = Cast<ATurnManager>(
		UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass()));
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
