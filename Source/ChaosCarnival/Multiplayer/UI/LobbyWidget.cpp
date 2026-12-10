#include "LobbyWidget.h"
#include "Audio/GameSounds.h"

#include "Multiplayer/LanSessionSubsystem.h"
#include "Multiplayer/LobbyGameMode.h"
#include "Multiplayer/LobbyGameState.h"
#include "Multiplayer/LobbyPlayerController.h"
#include "Multiplayer/LobbyPlayerState.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Blueprint/WidgetTree.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"

#define LOCTEXT_NAMESPACE "LobbyWidget"

/** Passes every key press to the lobby screen, before any widget sees it, and never stops the key. */
class FLobbySecretCodeListener : public IInputProcessor
{
public:
	explicit FLobbySecretCodeListener(ULobbyWidget& InLobby) : Lobby(&InLobby) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		// Holding a key down repeats it; that is still one key typed.
		if (ULobbyWidget* LobbyWidget = Lobby.Get(); LobbyWidget && !InKeyEvent.IsRepeat())
		{
			LobbyWidget->HandleKeyPressed(InKeyEvent.GetKey());
		}
		return false;
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("LobbySecretCode"); }

private:
	TWeakObjectPtr<ULobbyWidget> Lobby;
};

const TArray<FKey>& ULobbyWidget::GetSecretCode()
{
	static const TArray<FKey> Code = {EKeys::Up, EKeys::Up, EKeys::Down, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::Left, EKeys::Right};
	return Code;
}

bool ULobbyWidget::AddSecretCodeKey(TArray<FKey>& TypedKeys, const FKey& Key)
{
	const FKey Arrow = Key == EKeys::Gamepad_DPad_Up ? EKeys::Up
		: Key == EKeys::Gamepad_DPad_Down ? EKeys::Down
		: Key == EKeys::Gamepad_DPad_Left ? EKeys::Left
		: Key == EKeys::Gamepad_DPad_Right ? EKeys::Right
		: Key;

	const TArray<FKey>& Code = GetSecretCode();
	TypedKeys.Add(Arrow);
	if (TypedKeys.Num() > Code.Num())
	{
		TypedKeys.RemoveAt(0, TypedKeys.Num() - Code.Num());
	}
	if (TypedKeys != Code)
	{
		return false;
	}
	TypedKeys.Reset();
	return true;
}

void ULobbyWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (FSlateApplication::IsInitialized() && !SecretCodeListener)
	{
		SecretCodeListener = MakeShared<FLobbySecretCodeListener>(*this);
		FSlateApplication::Get().RegisterInputPreProcessor(SecretCodeListener);
	}
}

void ULobbyWidget::NativeDestruct()
{
	if (SecretCodeListener && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(SecretCodeListener);
	}
	SecretCodeListener.Reset();
	TypedKeys.Reset();

	Super::NativeDestruct();
}

void ULobbyWidget::HandleKeyPressed(const FKey& Key)
{
	// Every key press on this computer comes here. In the editor several players can play in their own windows,
	// so only count the keys typed in this player's window.
	const UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	const TSharedPtr<SWindow> Window = Viewport ? Viewport->GetWindow() : nullptr;
	if (!Window || Window != FSlateApplication::Get().GetActiveTopLevelRegularWindow())
	{
		return;
	}

	if (AddSecretCodeKey(TypedKeys, Key))
	{
		// Only this player hears it: it's their secret.
		UGameSounds::Play(this, UGameSounds::Get().SecretUnlock);
		if (ALobbyPlayerController* Controller = Cast<ALobbyPlayerController>(GetOwningPlayer()))
		{
			Controller->ServerUnlockSecretCharacters();
		}
	}
}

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

	const bool bHost = IsHost();
	if (bHost && !RoundsButton)
	{
		CreateRoundsButton();
	}

	StartButton->OnClicked.AddDynamic(this, &ULobbyWidget::HandleStartClicked);
	LeaveButton->OnClicked.AddDynamic(this, &ULobbyWidget::HandleLeaveClicked);
	if (RoundsButton)
	{
		RoundsButton->OnClicked.AddDynamic(this, &ULobbyWidget::HandleRoundsClicked);
		// The others see the number of rounds in the status text instead.
		RoundsButton->SetVisibility(bHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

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

void ULobbyWidget::CreateRoundsButton()
{
	if (!WidgetTree)
	{
		return;
	}

	// The row the Start button is in: the first panel above it that holds something else too (the Leave button).
	UWidget* StartBranch = StartButton;
	UPanelWidget* Row = StartButton->GetParent();
	while (Row && Row->GetChildrenCount() < 2)
	{
		StartBranch = Row;
		Row = Row->GetParent();
	}
	if (!Row || Row->IsA<UCanvasPanel>())
	{
		UE_LOG(LogTemp, Warning, TEXT("Lobby: the Start button is not in a row of buttons, so there is no rounds button. "
			"Add a Button named RoundsButton, with a Text named RoundsText on it, to WBP_Lobby."));
		return;
	}

	RoundsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RoundsButton"));
	RoundsButton->SetStyle(StartButton->GetStyle());
	RoundsButton->SetColorAndOpacity(StartButton->GetColorAndOpacity());
	RoundsButton->SetBackgroundColor(StartButton->GetBackgroundColor());

	RoundsText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RoundsText"));
	RoundsText->SetJustification(ETextJustify::Center);
	if (const UTextBlock* StartText = Cast<UTextBlock>(StartButton->GetContent()))
	{
		RoundsText->SetFont(StartText->GetFont());
		RoundsText->SetColorAndOpacity(StartText->GetColorAndOpacity());
		RoundsText->SetShadowOffset(StartText->GetShadowOffset());
		RoundsText->SetShadowColorAndOpacity(StartText->GetShadowColorAndOpacity());
	}
	RoundsButton->AddChild(RoundsText, StartButton->GetContentSlot());

	UWidget* RoundsBranch = RoundsButton;
	if (const USizeBox* StartSize = Cast<USizeBox>(StartBranch))
	{
		USizeBox* RoundsSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RoundsSizeBox"));
		if (StartSize->IsWidthOverride())
		{
			RoundsSize->SetWidthOverride(StartSize->GetWidthOverride());
		}
		if (StartSize->IsHeightOverride())
		{
			RoundsSize->SetHeightOverride(StartSize->GetHeightOverride());
		}
		RoundsSize->AddChild(RoundsButton, StartSize->GetContentSlot());
		RoundsBranch = RoundsSize;
	}

	// Before Start, with the same spacing and alignment as Start.
	Row->InsertChildAt(Row->GetChildIndex(StartBranch), RoundsBranch, StartBranch->Slot);
}

int32 ULobbyWidget::GetRoundCount() const
{
	const UWorld* World = GetWorld();
	const ALobbyGameState* LobbyState = World ? World->GetGameState<ALobbyGameState>() : nullptr;
	return LobbyState ? LobbyState->GetRoundCount() : ALobbyGameMode::GetRoundChoices()[0];
}

/**
 * The host sees whether the game can start and the number of rounds on its button; the others see who they are
 * waiting for and how many rounds the game will last.
 */
void ULobbyWidget::UpdateStatus()
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const int32 Players = GameState ? GameState->PlayerArray.Num() : 0;
	const int32 Rounds = GetRoundCount();

	if (RoundsText)
	{
		RoundsText->SetText(FText::Format(LOCTEXT("Rounds", "Rounds: {0}"), Rounds));
	}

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
		? FText::Format(LOCTEXT("WaitingForHostUnknown", "Waiting for the host to start the game... ({0} rounds)"), Rounds)
		: FText::Format(LOCTEXT("WaitingForHost", "Waiting for {0} to start the game... ({1} rounds)"),
			FText::FromString(HostName), Rounds));
}

void ULobbyWidget::HandleStartClicked()
{
	if (ALobbyGameMode* Lobby = GetWorld() ? GetWorld()->GetAuthGameMode<ALobbyGameMode>() : nullptr)
	{
		Lobby->StartGame();
	}
}

void ULobbyWidget::HandleRoundsClicked()
{
	if (ALobbyGameMode* Lobby = GetWorld() ? GetWorld()->GetAuthGameMode<ALobbyGameMode>() : nullptr)
	{
		Lobby->ChangeRoundCount(1);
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
