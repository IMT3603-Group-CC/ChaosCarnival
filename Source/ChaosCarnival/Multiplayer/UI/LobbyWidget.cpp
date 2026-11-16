#include "LobbyWidget.h"

#include "Multiplayer/LanSessionSubsystem.h"
#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/LobbyPlayerState.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"

#define LOCTEXT_NAMESPACE "LobbyWidget"

/**
 * Connects the buttons, and shows the host's address on the host's screen so the others can join by address.
 */
void ULobbyWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// The screen takes keyboard focus when it opens, so the keyboard and gamepad can use it.
	SetIsFocusable(true);

	StartButton->OnClicked.AddDynamic(this, &ULobbyWidget::HandleStartClicked);
	LeaveButton->OnClicked.AddDynamic(this, &ULobbyWidget::HandleLeaveClicked);

	const bool bHost = IsHost();
	StartButton->SetVisibility(bHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	AddressText->SetVisibility(bHost ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	if (!bHost)
	{
		return;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const ULanSessionSubsystem* Lan = GameInstance ? GameInstance->GetSubsystem<ULanSessionSubsystem>() : nullptr;
	const TArray<FString> Addresses = Lan ? Lan->GetLocalAddresses() : TArray<FString>();

	AddressText->SetText(Addresses.IsEmpty()
		? LOCTEXT("NoAddress", "No network found: others cannot join.")
		: FText::Format(LOCTEXT("Address", "Others can join with: {0}"), FText::FromString(FString::Join(Addresses, TEXT("  or  ")))));
}

void ULobbyWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	UpdatePlayerList();
	UpdateStatus();
}

/**
 * Shows one line per player: their name, "(host)" for the host and "(you)" for this player.
 * Only rebuilt when something changed.
 */
void ULobbyWidget::UpdatePlayerList()
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!GameState)
	{
		return;
	}

	TArray<FString> Lines;
	for (const APlayerState* PlayerState : GameState->PlayerArray)
	{
		if (!PlayerState)
		{
			continue;
		}

		FString Line = PlayerState->GetPlayerName();

		const ALobbyPlayerState* LobbyPlayer = Cast<ALobbyPlayerState>(PlayerState);
		if (LobbyPlayer && LobbyPlayer->IsHost())
		{
			Line += LOCTEXT("HostTag", "  (host)").ToString();
		}

		if (PlayerState == GetOwningPlayerState())
		{
			Line += LOCTEXT("YouTag", "  (you)").ToString();
		}

		Lines.Add(Line);
	}

	const FString Players = FString::Join(Lines, TEXT("\n"));
	if (Players == ShownPlayers)
	{
		return;
	}

	ShownPlayers = Players;
	PlayerList->ClearChildren();

	// The names use the status text's font and colour, a bit bigger.
	FSlateFontInfo NameFont = StatusText->GetFont();
	NameFont.Size = PlayerNameSize;

	for (const FString& Line : Lines)
	{
		UTextBlock* NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		NameText->SetText(FText::FromString(Line));
		NameText->SetFont(NameFont);
		NameText->SetColorAndOpacity(StatusText->GetColorAndOpacity());
		NameText->SetShadowOffset(StatusText->GetShadowOffset());
		NameText->SetShadowColorAndOpacity(StatusText->GetShadowColorAndOpacity());
		NameText->SetJustification(ETextJustify::Center);
		NameText->SetVisibility(ESlateVisibility::HitTestInvisible);
		PlayerList->AddChild(NameText);
	}
}

/**
 * The host sees whether the game can start; the others see who they are waiting for.
 */
void ULobbyWidget::UpdateStatus()
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const int32 Players = GameState ? GameState->PlayerArray.Num() : 0;

	if (IsHost())
	{
		const ALobbyGameMode* Lobby = World->GetAuthGameMode<ALobbyGameMode>();
		const bool bCanStart = Lobby && Lobby->CanStartGame();
		StartButton->SetIsEnabled(bCanStart);

		StatusText->SetText(bCanStart
			? FText::Format(LOCTEXT("Ready", "{0} players. Press Start when everyone is in."), Players)
			: FText::Format(LOCTEXT("WaitingForPlayers", "Waiting for players... ({0}/{1}, at least {2})"),
				Players, ULanSessionSubsystem::MaxPlayers, ALobbyGameMode::MinPlayers));
		return;
	}

	FString HostName;
	if (GameState)
	{
		for (const APlayerState* PlayerState : GameState->PlayerArray)
		{
			const ALobbyPlayerState* LobbyPlayer = Cast<ALobbyPlayerState>(PlayerState);
			if (LobbyPlayer && LobbyPlayer->IsHost())
			{
				HostName = LobbyPlayer->GetPlayerName();
			}
		}
	}

	StatusText->SetText(HostName.IsEmpty()
		? LOCTEXT("WaitingForHostUnknown", "Waiting for the host to start the game...")
		: FText::Format(LOCTEXT("WaitingForHost", "Waiting for {0} to start the game..."), FText::FromString(HostName)));
}

void ULobbyWidget::HandleStartClicked()
{
	if (ALobbyGameMode* Lobby = GetWorld() ? GetWorld()->GetAuthGameMode<ALobbyGameMode>() : nullptr)
	{
		Lobby->StartGame();
	}
}

void ULobbyWidget::HandleLeaveClicked()
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (ULanSessionSubsystem* Lan = GameInstance ? GameInstance->GetSubsystem<ULanSessionSubsystem>() : nullptr)
	{
		Lan->LeaveGame();
	}
}

bool ULobbyWidget::IsHost() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() == NM_ListenServer;
}

#undef LOCTEXT_NAMESPACE
