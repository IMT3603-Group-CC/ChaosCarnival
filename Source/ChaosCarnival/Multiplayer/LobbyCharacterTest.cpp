#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/LobbyPlayerState.h"
#include "Multiplayer/UI/LobbyWidget.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLobbyCharacterTest,
	"ChaosCarnival.Lobby.UniqueCharacters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Players in the lobby each get their own slab and a character nobody else has, can only change to a free character,
 * and take their character with them to the board.
 */
bool FLobbyCharacterTest::RunTest(const FString& Parameters)
{
	// The stepping rule on its own, with four characters.
	TestEqual(TEXT("Next skips taken characters"), ALobbyGameMode::FindFreeCharacter({1, 2}, 0, 1, 4), 3);
	TestEqual(TEXT("Back wraps round to the end"), ALobbyGameMode::FindFreeCharacter({3}, 0, -1, 4), 2);
	TestEqual(TEXT("Next wraps round to the start"), ALobbyGameMode::FindFreeCharacter({}, 3, 1, 4), 0);
	TestEqual(TEXT("Nothing free when every other character is taken"), ALobbyGameMode::FindFreeCharacter({0, 2, 3}, 1, 1, 4), INDEX_NONE);
	TestEqual(TEXT("Without a character, next starts at the first"), ALobbyGameMode::FindFreeCharacter({}, INDEX_NONE, 1, 4), 0);

	const int32 CharacterCount = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters.Num();
	const TArray<int32> Open = UChaosCarnivalSettings::GetOpenCharacters();
	if (!TestEqual(TEXT("Four characters to pick from without the secret code"), Open.Num(), 4)) return false;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
	// Like a real level: the GameMode makes its GameState, and PlayerStates add themselves to it.
	World->InitializeActorsForPlay(FURL());
	ALobbyGameMode* Lobby = World->SpawnActor<ALobbyGameMode>();
	if (!TestNotNull(TEXT("Lobby has a GameState"), Lobby ? Lobby->GameState.Get() : nullptr)) return false;

	TArray<ALobbyPlayerState*> Players;
	TSet<int32> Slabs;
	TSet<int32> Characters;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		ALobbyPlayerState* Player = World->SpawnActor<ALobbyPlayerState>();
		Lobby->SeatPlayer(Player);
		Players.Add(Player);
		Slabs.Add(Player->GetSlabIndex());
		Characters.Add(Player->GetCharacterIndex());
		TestTrue(TEXT("Joining player gets a character"), Player->GetCharacterIndex() >= 0 && Player->GetCharacterIndex() < CharacterCount);
		TestTrue(TEXT("Joining player never gets a secret character"), Open.Contains(Player->GetCharacterIndex()));
	}
	TestTrue(TEXT("Players fill slabs 0 to 3"),
		Slabs.Num() == 4 && Slabs.Contains(0) && Slabs.Contains(1) && Slabs.Contains(2) && Slabs.Contains(3));
	TestEqual(TEXT("No two players get the same character"), Characters.Num(), 4);

	const int32 FirstCharacter = Players[0]->GetCharacterIndex();
	// The secret characters are free, but can't be picked without the secret code.
	TestFalse(TEXT("With four players there is no free character to change to"), Lobby->ChangeCharacter(Players[0], 1));
	TestEqual(TEXT("A refused change keeps the character"), Players[0]->GetCharacterIndex(), FirstCharacter);

	// The last player leaves: their slab and character are free again.
	const int32 FreedSlab = Players[3]->GetSlabIndex();
	const int32 FreedCharacter = Players[3]->GetCharacterIndex();
	Players[3]->Destroy();
	Players.RemoveAt(3);
	TestTrue(TEXT("A free character can be picked"), Lobby->ChangeCharacter(Players[0], 1));
	TestEqual(TEXT("The change lands on the only free character"), Players[0]->GetCharacterIndex(), FreedCharacter);

	ALobbyPlayerState* Newcomer = World->SpawnActor<ALobbyPlayerState>();
	Lobby->SeatPlayer(Newcomer);
	TestEqual(TEXT("A new player gets the free slab"), Newcomer->GetSlabIndex(), FreedSlab);
	TestEqual(TEXT("A new player gets the free character"), Newcomer->GetCharacterIndex(), FirstCharacter);

	// Travelling to the board: the board PlayerState gets the lobby character.
	AChaosCarnivalPlayerState* BoardPlayer = World->SpawnActor<AChaosCarnivalPlayerState>();
	Players[1]->DispatchCopyProperties(BoardPlayer);
	TestEqual(TEXT("The board player keeps the lobby character"), BoardPlayer->GetCharacterIndex(), Players[1]->GetCharacterIndex());

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLobbySecretCharactersTest,
	"ChaosCarnival.Lobby.SecretCharacters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * The easter egg characters can only be picked in the lobby after typing up, up, down, down, left, right, left, right.
 * Then the player gets one straight away, and the arrows reach the others.
 */
bool FLobbySecretCharactersTest::RunTest(const FString& Parameters)
{
	// Types the keys one by one; true if the last one completed the code.
	TArray<FKey> Typed;
	auto Type = [&Typed](const TArray<FKey>& Keys)
	{
		bool bCompleted = false;
		for (const FKey& Key : Keys)
		{
			bCompleted = ULobbyWidget::AddSecretCodeKey(Typed, Key);
		}
		return bCompleted;
	};
	TestTrue(TEXT("Typing the code completes it"), Type(ULobbyWidget::GetSecretCode()));
	TestFalse(TEXT("It starts again once completed"), Type({EKeys::Right}));
	Typed.Reset();
	TestTrue(TEXT("Keys typed before the code don't matter"), Type({EKeys::Up, EKeys::A, EKeys::Up,
		EKeys::Up, EKeys::Down, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::Left, EKeys::Right}));
	TestFalse(TEXT("Another key in the middle breaks the code"), Type({EKeys::Up, EKeys::Up, EKeys::Down,
		EKeys::Down, EKeys::Left, EKeys::SpaceBar, EKeys::Right, EKeys::Left, EKeys::Right}));
	Typed.Reset();
	TestTrue(TEXT("The d-pad works like the arrow keys"), Type({EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Up,
		EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right,
		EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right}));

	const TArray<FPlayerCharacterOption>& Characters = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters;
	const TArray<int32> Open = UChaosCarnivalSettings::GetOpenCharacters();
	TArray<int32> Secret;
	for (int32 Index = 0; Index < Characters.Num(); ++Index)
	{
		if (Characters[Index].bSecret)
		{
			Secret.Add(Index);
		}
	}
	if (!TestEqual(TEXT("Three secret characters"), Secret.Num(), 3)) return false;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
	World->InitializeActorsForPlay(FURL());
	ALobbyGameMode* Lobby = World->SpawnActor<ALobbyGameMode>();
	if (!TestNotNull(TEXT("Lobby has a GameState"), Lobby ? Lobby->GameState.Get() : nullptr)) return false;

	TArray<ALobbyPlayerState*> Players;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Players.Add(World->SpawnActor<ALobbyPlayerState>());
		Lobby->SeatPlayer(Players.Last());
	}

	TestTrue(TEXT("Typing the code gives the player a secret character"), Lobby->UnlockSecretCharacters(Players[0]));
	TestEqual(TEXT("The first secret character"), Players[0]->GetCharacterIndex(), Secret[0]);
	TestTrue(TEXT("Then the arrows reach the other secret characters"), Lobby->ChangeCharacter(Players[0], 1));
	TestEqual(TEXT("Next is the second secret character"), Players[0]->GetCharacterIndex(), Secret[1]);
	TestTrue(TEXT("Another player who types the code gets one too"), Lobby->UnlockSecretCharacters(Players[1]));
	TestEqual(TEXT("The secret character nobody has"), Players[1]->GetCharacterIndex(), Secret[0]);

	// Two open characters are free now, but the secret one left isn't for players without the code.
	for (int32 Step = 0; Step < Characters.Num(); ++Step)
	{
		TestTrue(TEXT("Without the code the arrows change the character"), Lobby->ChangeCharacter(Players[2], 1));
		TestTrue(TEXT("Without the code the arrows skip the secret characters"), Open.Contains(Players[2]->GetCharacterIndex()));
	}
	TestTrue(TEXT("The last secret character goes to the next player with the code"), Lobby->UnlockSecretCharacters(Players[3]));
	TestEqual(TEXT("The last secret character"), Players[3]->GetCharacterIndex(), Secret[2]);

	AChaosCarnivalPlayerState* BoardPlayer = World->SpawnActor<AChaosCarnivalPlayerState>();
	Players[0]->DispatchCopyProperties(BoardPlayer);
	TestEqual(TEXT("The board player keeps the secret character"), BoardPlayer->GetCharacterIndex(), Secret[1]);

	World->DestroyWorld(false);
	return true;
}

#endif
