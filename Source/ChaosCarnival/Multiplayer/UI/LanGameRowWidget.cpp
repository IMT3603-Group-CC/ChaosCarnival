#include "LanGameRowWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "LanGameRowWidget"

void ULanGameRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	JoinButton->OnClicked.AddDynamic(this, &ULanGameRowWidget::HandleJoinClicked);
}

/**
 * Shows a game in this row, and greys out Join when the game is full.
 *
 * @param NewGame The game to show
 */
void ULanGameRowWidget::SetGame(const FLanGameInfo& NewGame)
{
	Game = NewGame;

	InfoText->SetText(FText::Format(
		LOCTEXT("GameInfo", "{0}'s game  ·  {1}/{2} players  ·  {3} ms"),
		FText::FromString(Game.HostName),
		Game.Players,
		Game.MaxPlayers,
		Game.PingMs
	));

	JoinButton->SetIsEnabled(Game.MaxPlayers <= 0 || Game.Players < Game.MaxPlayers);
}

void ULanGameRowWidget::HandleJoinClicked()
{
	OnJoinClicked.Broadcast(Game.Index);
}

#undef LOCTEXT_NAMESPACE
