#include "LobbyGameMode.h"

#include "Multiplayer/LanSessionSubsystem.h"
#include "Multiplayer/LobbyGameState.h"
#include "Multiplayer/LobbyPlayerController.h"
#include "Multiplayer/LobbyPlayerState.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ALobbyGameMode::ALobbyGameMode()
{
	// Players keep their connection and name when the host takes everyone to the board.
	bUseSeamlessTravel = true;

	// Nobody walks around in the lobby: it is only a screen.
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ALobbyPlayerController::StaticClass();
	PlayerStateClass = ALobbyPlayerState::StaticClass();
	GameStateClass = ALobbyGameState::StaticClass();
}

const TArray<int32>& ALobbyGameMode::GetRoundChoices()
{
	static const TArray<int32> Choices = {10, 15, 20};
	return Choices;
}

int32 ALobbyGameMode::GetNextRoundCount(int32 Current, int32 Direction)
{
	const TArray<int32>& Choices = GetRoundChoices();
	const int32 Index = Choices.Find(Current);
	if (Index == INDEX_NONE)
	{
		return Choices[0];
	}
	const int32 Step = Direction < 0 ? -1 : 1;
	return Choices[(Index + Step + Choices.Num()) % Choices.Num()];
}

int32 ALobbyGameMode::GetRoundCount() const
{
	const ALobbyGameState* LobbyState = GetGameState<ALobbyGameState>();
	return LobbyState ? LobbyState->GetRoundCount() : GetRoundChoices()[0];
}

bool ALobbyGameMode::ChangeRoundCount(int32 Direction)
{
	ALobbyGameState* LobbyState = GetGameState<ALobbyGameState>();
	if (bStarting || !LobbyState)
	{
		return false;
	}

	const int32 NewCount = GetNextRoundCount(LobbyState->GetRoundCount(), Direction);
	if (NewCount == LobbyState->GetRoundCount())
	{
		return false;
	}
	LobbyState->SetRoundCount(NewCount);
	return true;
}

/**
 * Turns away players once the lobby is full or the game has started. They see the reason on their main menu.
 */
void ALobbyGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);

	if (!ErrorMessage.IsEmpty())
	{
		return;
	}

	if (bStarting)
	{
		ErrorMessage = TEXT("The game has already started.");
	}
	else if (GetNumPlayers() >= ULanSessionSubsystem::MaxPlayers)
	{
		ErrorMessage = TEXT("The lobby is full.");
	}
}

/**
 * Gives the new player the name they typed on the LAN screen. It comes in its own option, because the engine
 * fills "?Name=" with the network account's name (the computer's name).
 */
FString ALobbyGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString ErrorMessage = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);

	const FString TypedName = UGameplayStatics::ParseOption(Options, ULanSessionSubsystem::PlayerNameOption)
		.TrimStartAndEnd()
		.Left(ULanSessionSubsystem::MaxNameLength);

	if (ErrorMessage.IsEmpty() && !TypedName.IsEmpty())
	{
		ChangeName(NewPlayerController, TypedName, false);
	}

	return ErrorMessage;
}

/**
 * Marks the host (the player on the machine running the lobby), and updates the player count other machines see.
 */
void ALobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	ALobbyPlayerState* LobbyPlayer = NewPlayer ? NewPlayer->GetPlayerState<ALobbyPlayerState>() : nullptr;
	if (LobbyPlayer)
	{
		LobbyPlayer->SetIsHost(NewPlayer->IsLocalController());
		SeatPlayer(LobbyPlayer);
	}

	UpdateAdvertisedPlayerCount();
}

/**
 * The lowest free slab, so players fill the lobby from the first slab, and a random free character, which they can change.
 */
void ALobbyGameMode::SeatPlayer(ALobbyPlayerState* Player)
{
	TArray<int32> TakenSlabs;
	TArray<int32> TakenCharacters;
	GetTaken(Player, TakenSlabs, TakenCharacters);

	for (int32 Slab = 0; Slab < ULanSessionSubsystem::MaxPlayers; ++Slab)
	{
		if (!TakenSlabs.Contains(Slab))
		{
			Player->SetSlabIndex(Slab);
			break;
		}
	}

	TArray<int32> FreeCharacters;
	for (const int32 Character : UChaosCarnivalSettings::GetOpenCharacters())
	{
		if (!TakenCharacters.Contains(Character))
		{
			FreeCharacters.Add(Character);
		}
	}
	if (!FreeCharacters.IsEmpty())
	{
		Player->SetCharacterIndex(FreeCharacters[FMath::RandHelper(FreeCharacters.Num())]);
	}
}

bool ALobbyGameMode::ChangeCharacter(ALobbyPlayerState* Player, int32 Direction)
{
	if (!Player || bStarting)
	{
		return false;
	}

	TArray<int32> TakenSlabs;
	TArray<int32> TakenCharacters;
	GetTaken(Player, TakenSlabs, TakenCharacters);

	const TArray<FPlayerCharacterOption>& Characters = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters;
	// Without the secret code, the secret characters are skipped like taken ones.
	for (int32 Character = 0; Character < Characters.Num() && !Player->HasSecretCharacters(); ++Character)
	{
		if (Characters[Character].bSecret)
		{
			TakenCharacters.Add(Character);
		}
	}

	const int32 Next = FindFreeCharacter(TakenCharacters, Player->GetCharacterIndex(), Direction, Characters.Num());
	if (Next == INDEX_NONE)
	{
		return false;
	}

	Player->SetCharacterIndex(Next);
	return true;
}

bool ALobbyGameMode::UnlockSecretCharacters(ALobbyPlayerState* Player)
{
	if (!Player || bStarting)
	{
		return false;
	}
	Player->UnlockSecretCharacters();

	TArray<int32> TakenSlabs;
	TArray<int32> TakenCharacters;
	GetTaken(Player, TakenSlabs, TakenCharacters);

	const TArray<FPlayerCharacterOption>& Characters = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters;
	for (int32 Character = 0; Character < Characters.Num(); ++Character)
	{
		if (Characters[Character].bSecret && !TakenCharacters.Contains(Character))
		{
			Player->SetCharacterIndex(Character);
			return true;
		}
	}
	return false;
}

int32 ALobbyGameMode::FindFreeCharacter(const TArray<int32>& Taken, int32 From, int32 Direction, int32 Count)
{
	if (Count <= 0)
	{
		return INDEX_NONE;
	}

	const int32 Step = Direction < 0 ? -1 : 1;
	const bool bHasCharacter = From >= 0 && From < Count;
	// Without a character, start just outside the list so the first step lands on its first (or last) character.
	const int32 Start = bHasCharacter ? From : (Step > 0 ? -1 : Count);
	const int32 Tries = bHasCharacter ? Count - 1 : Count;

	for (int32 Try = 1; Try <= Tries; ++Try)
	{
		const int32 Candidate = ((Start + Step * Try) % Count + Count) % Count;
		if (!Taken.Contains(Candidate))
		{
			return Candidate;
		}
	}
	return INDEX_NONE;
}

void ALobbyGameMode::GetTaken(const ALobbyPlayerState* Except, TArray<int32>& OutSlabs, TArray<int32>& OutCharacters) const
{
	if (!GameState)
	{
		return;
	}

	for (const APlayerState* PlayerState : GameState->PlayerArray)
	{
		const ALobbyPlayerState* Other = Cast<ALobbyPlayerState>(PlayerState);
		if (Other && Other != Except)
		{
			OutSlabs.Add(Other->GetSlabIndex());
			OutCharacters.Add(Other->GetCharacterIndex());
		}
	}
}

void ALobbyGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	// The leaving player is still counted during this call, so the count is updated on the next frame.
	GetWorldTimerManager().SetTimerForNextTick(this, &ALobbyGameMode::UpdateAdvertisedPlayerCount);
}

bool ALobbyGameMode::CanStartGame() const
{
	// The players in the lobby. GetNumPlayers would count the same, but cannot be used in a const function.
	const int32 Players = GameState ? GameState->PlayerArray.Num() : 0;
	return !bStarting && Players >= MinPlayers && Players <= ULanSessionSubsystem::MaxPlayers;
}

/**
 * Starts the game: hides it from other players' lists, then takes everyone to the board.
 * The board's TurnManager waits for exactly this many players, and ends the game after the rounds the host chose.
 *
 * @return true if the game is starting
 */
bool ALobbyGameMode::StartGame()
{
	if (!CanStartGame())
	{
		return false;
	}

	const FString BoardPath = GetDefault<UChaosCarnivalSettings>()->BoardMap.GetLongPackageName();
	if (BoardPath.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("Lobby: set the Board Map in Project Settings > Game > Chaos Carnival > Multiplayer."));
		return false;
	}

	bStarting = true;

	if (ULanSessionSubsystem* Lan = GetGameInstance()->GetSubsystem<ULanSessionSubsystem>())
	{
		Lan->CloseToNewPlayers();
	}

	// The host's own player does not get a travel message like the others, so give its input back here.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ALobbyPlayerController* LobbyController = Cast<ALobbyPlayerController>(It->Get()))
		{
			LobbyController->RestoreGameInput();
		}
	}

	const FString TravelUrl = FString::Printf(TEXT("%s?listen?Players=%d?Rounds=%d"), *BoardPath, GetNumPlayers(), GetRoundCount());
	UE_LOG(LogTemp, Log, TEXT("Lobby: starting the game with %d players and %d rounds (%s)."), GetNumPlayers(), GetRoundCount(), *TravelUrl);

	GetWorld()->ServerTravel(TravelUrl);
	return true;
}

void ALobbyGameMode::UpdateAdvertisedPlayerCount()
{
	if (ULanSessionSubsystem* Lan = GetGameInstance()->GetSubsystem<ULanSessionSubsystem>())
	{
		Lan->UpdateAdvertisedPlayerCount(GetNumPlayers());
	}
}
