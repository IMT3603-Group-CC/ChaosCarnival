#include "ChaosCarnivalGameModeBase.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "UI/ChaosCarnivalHUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "UObject/ConstructorHelpers.h"

#include "TurnSystem/TurnManager.h"
#include "Kismet/GameplayStatics.h"


AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
	HUDClass = AChaosCarnivalHUD::StaticClass();
	PlayerStateClass = AChaosCarnivalPlayerState::StaticClass();

	PlayerControllerClass = AChaosCarnivalPlayerController::StaticClass();
	GameStateClass = AGameStateBase::StaticClass();

	static ConstructorHelpers::FClassFinder<APawn> PlayerBP(
		TEXT("/Game/ChaosCarnavial/Blueprints/BP_CCplayer")
	);

	if (PlayerBP.Succeeded())
	{
		DefaultPawnClass = PlayerBP.Class;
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