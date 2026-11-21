#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/LobbyPlayerState.h"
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
	if (!TestEqual(TEXT("Four characters to pick from"), CharacterCount, 4)) return false;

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
	}
	TestTrue(TEXT("Players fill slabs 0 to 3"),
		Slabs.Num() == 4 && Slabs.Contains(0) && Slabs.Contains(1) && Slabs.Contains(2) && Slabs.Contains(3));
	TestEqual(TEXT("No two players get the same character"), Characters.Num(), 4);

	const int32 FirstCharacter = Players[0]->GetCharacterIndex();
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

#endif
