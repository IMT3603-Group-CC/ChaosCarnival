#include "SafeRaceGameMode.h"
#include "SafeCrackingPawn.h"
#include "SafeRaceManager.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Settings/ChaosCarnivalSettings.h"

ASafeRaceGameMode::ASafeRaceGameMode()
{
	DefaultPawnClass = ASafeCrackingPawn::StaticClass();
	HUDClass = AHUD::StaticClass();
	bPauseable = false;
}

int32 ASafeRaceGameMode::GetRacePlayerCount() const
{
	const int32 Requested = GetRequestedPlayerCount();
	return Requested == INDEX_NONE ? SafeRules::MaxPlayers : FMath::Clamp(Requested, SafeRules::MinPlayers, SafeRules::MaxPlayers);
}

void ASafeRaceGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& ID, FString& Error)
{
	Super::PreLogin(Options, Address, ID, Error);
	if (GetNumPlayers() >= GetRacePlayerCount()) Error = TEXT("This safe race is full.");
	for (TActorIterator<ASafeRaceManager> It(GetWorld()); It; ++It)
		if (It->Phase != ESafeRacePhase::WaitingForPlayers) Error = TEXT("This safe race has already started.");
}

void ASafeRaceGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	int32 Competitors = 0;
	for (TActorIterator<ASafeCrackingPawn> It(GetWorld()); It; ++It) if (It->GetController()) ++Competitors;
	bool Closed = Competitors >= GetRacePlayerCount();
	for (TActorIterator<ASafeRaceManager> It(GetWorld()); It; ++It) Closed |= It->Phase != ESafeRacePhase::WaitingForPlayers;
	// PreLogin can overlap across connections; enforce capacity again before possession.
	if (Closed) { NewPlayer->StartSpectatingOnly(); return; }
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);
	if (auto* PS = NewPlayer->GetPlayerState<AChaosCarnivalPlayerState>())
	{
		// Never a secret character: those are only picked in the lobby.
		const TArray<int32> Open = UChaosCarnivalSettings::GetOpenCharacters();
		if (PS->GetCharacterIndex() == INDEX_NONE && Open.Num() > 0) PS->SetCharacterIndex(Open[Competitors % Open.Num()]);
	}
}
