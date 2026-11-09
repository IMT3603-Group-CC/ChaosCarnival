#include "ChaosCarnivalGameModeBase.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "UObject/ConstructorHelpers.h"

#include "TurnSystem/TurnManager.h"
#include "Kismet/GameplayStatics.h"


AChaosCarnivalGameModeBase::AChaosCarnivalGameModeBase()
{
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
