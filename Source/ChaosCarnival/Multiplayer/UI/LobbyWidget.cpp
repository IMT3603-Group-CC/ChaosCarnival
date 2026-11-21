#include "LobbyWidget.h"

#include "Multiplayer/LanSessionSubsystem.h"
#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/LobbyPlayerState.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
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

	// The lobby scene behind the screen shows who has joined, on their slabs.
	for (UWidget* Hidden : {static_cast<UWidget*>(PlayerList), Background.Get(), Title.Get()})
	{
		if (Hidden)
		{
			Hidden->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// The rest goes in a bar along the bottom, so the players on their slabs stay in view.
	UWidget* Content = StatusText;
	while (Content && Content->GetParent() && !Content->GetParent()->IsA<UCanvasPanel>())
	{
		Content = Content->GetParent();
	}
	if (UCanvasPanelSlot* ContentSlot = Content ? Cast<UCanvasPanelSlot>(Content->Slot) : nullptr)
	{
		ContentSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		ContentSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		ContentSlot->SetPosition(FVector2D(0.0f, -32.0f));
		ContentSlot->SetAutoSize(true);
	}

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

	UpdateStatus();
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
