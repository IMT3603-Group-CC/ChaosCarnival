#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Core/ChaosCarnivalGameModeBase.h"
#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/LobbyGameState.h"
#include "Multiplayer/UI/LobbyWidget.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLobbyRoundsTest,
	"ChaosCarnival.Lobby.RoundChoice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * The host chooses 10, 15 or 20 rounds in the lobby, the choice goes to the board in the travel options,
 * and the lobby screen gets a rounds button next to Start.
 */
bool FLobbyRoundsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("The choices are 10, 15 and 20"), ALobbyGameMode::GetRoundChoices(), TArray<int32>({10, 15, 20}));
	TestEqual(TEXT("10 steps up to 15"), ALobbyGameMode::GetNextRoundCount(10, 1), 15);
	TestEqual(TEXT("15 steps up to 20"), ALobbyGameMode::GetNextRoundCount(15, 1), 20);
	TestEqual(TEXT("20 wraps round to 10"), ALobbyGameMode::GetNextRoundCount(20, 1), 10);
	TestEqual(TEXT("10 steps down to 20"), ALobbyGameMode::GetNextRoundCount(10, -1), 20);
	TestEqual(TEXT("A number that is not a choice goes back to the default"), ALobbyGameMode::GetNextRoundCount(7, 1), 10);

	// The host changes the rounds in the lobby; the lobby's GameState carries them to the other players.
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
		World->InitializeActorsForPlay(FURL());
		ALobbyGameMode* Lobby = World->SpawnActor<ALobbyGameMode>();
		ALobbyGameState* LobbyState = Lobby ? Cast<ALobbyGameState>(Lobby->GameState) : nullptr;
		if (TestNotNull(TEXT("The lobby has a lobby GameState"), LobbyState))
		{
			TestEqual(TEXT("A game lasts 10 rounds unless the host changes it"), Lobby->GetRoundCount(), 10);
			TestTrue(TEXT("The host can change the rounds"), Lobby->ChangeRoundCount(1));
			TestEqual(TEXT("The lobby GameState has the new rounds"), LobbyState->GetRoundCount(), 15);
			Lobby->ChangeRoundCount(1);
			TestEqual(TEXT("Again for 20 rounds"), Lobby->GetRoundCount(), 20);
			Lobby->ChangeRoundCount(1);
			TestEqual(TEXT("And round to 10 again"), Lobby->GetRoundCount(), 10);
		}
		World->DestroyWorld(false);
	}

	// The board's GameMode reads the rounds from the travel options, which the TurnManager then uses.
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
		World->InitializeActorsForPlay(FURL());
		AChaosCarnivalGameModeBase* Board = World->SpawnActor<AChaosCarnivalGameModeBase>();
		if (TestNotNull(TEXT("Board GameMode"), Board))
		{
			TestEqual(TEXT("Without the option the TurnManager keeps its own rounds"), Board->GetRequestedRoundCount(), INDEX_NONE);
			FString Error;
			Board->InitGame(TEXT("Board"), TEXT("?listen?Players=2?Rounds=15"), Error);
			TestEqual(TEXT("The board gets the host's rounds"), Board->GetRequestedRoundCount(), 15);
			TestEqual(TEXT("And still the player count"), Board->GetRequestedPlayerCount(), 2);
		}
		World->DestroyWorld(false);
	}

	// The real lobby screen: the rounds button is made just before Start, in the same row.
	const TSubclassOf<ULobbyWidget> WidgetClass = GetDefault<UChaosCarnivalSettings>()->LobbyWidgetClass.LoadSynchronous();
	if (!TestNotNull(TEXT("Lobby Widget Class is set"), WidgetClass.Get())) return false;
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!TestNotNull(TEXT("Isolated test world"), World)) return false;
		ULobbyWidget* Widget = CreateWidget<ULobbyWidget>(World, WidgetClass);
		if (TestNotNull(TEXT("Lobby screen"), Widget))
		{
			// The test world is not a listen server, so the screen made no rounds button for itself.
			if (!Widget->RoundsButton)
			{
				Widget->CreateRoundsButton();
			}
			if (TestNotNull(TEXT("The lobby screen has a rounds button"), Widget->RoundsButton.Get())
				&& TestNotNull(TEXT("with text on it"), Widget->RoundsText.Get()))
			{
				TestTrue(TEXT("The text is on the button"), Widget->RoundsText->GetParent() == Widget->RoundsButton);

				// Climb from each button to the row they share.
				auto BranchIn = [](UWidget* Widget, const UPanelWidget* Row)
				{
					while (Widget && Widget->GetParent() != Row) Widget = Widget->GetParent();
					return Widget;
				};
				UPanelWidget* Row = Widget->StartButton->GetParent();
				while (Row && !BranchIn(Widget->RoundsButton, Row)) Row = Row->GetParent();
				if (TestNotNull(TEXT("The rounds button is in the same row as Start"), Row))
				{
					TestEqual(TEXT("The rounds button comes just before Start"),
						Row->GetChildIndex(BranchIn(Widget->RoundsButton, Row)) + 1,
						Row->GetChildIndex(BranchIn(Widget->StartButton, Row)));
				}
			}
			Widget->UpdateStatus();
			if (Widget->RoundsText)
			{
				TestEqual(TEXT("The button shows the rounds"), Widget->RoundsText->GetText().ToString(), FString(TEXT("Rounds: 10")));
			}
		}
		World->DestroyWorld(false);
	}
	return true;
}

#endif
