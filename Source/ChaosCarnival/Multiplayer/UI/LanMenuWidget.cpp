#include "LanMenuWidget.h"

#include "Multiplayer/OnlineSessionSubsystem.h"
#include "Multiplayer/UI/LanGameRowWidget.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"

/**
 * Connects the buttons and the LAN session's messages.
 */
void ULanMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// The screen takes keyboard focus when it opens, so the keyboard and gamepad can use it.
	SetIsFocusable(true);

	HostButton->OnClicked.AddDynamic(this, &ULanMenuWidget::HandleHostClicked);
	RefreshButton->OnClicked.AddDynamic(this, &ULanMenuWidget::HandleRefreshClicked);
	JoinAddressButton->OnClicked.AddDynamic(this, &ULanMenuWidget::HandleJoinAddressClicked);
	BackButton->OnClicked.AddDynamic(this, &ULanMenuWidget::HandleBackClicked);
	NameBox->OnTextCommitted.AddDynamic(this, &ULanMenuWidget::HandleNameCommitted);

	if (OnlineToggle)
	{
		OnlineToggle->OnCheckStateChanged.AddDynamic(this, &ULanMenuWidget::HandleOnlineToggled);
	}
}

/**
 * Takes the mouse, fills in the remembered name, then shows what went wrong last time or looks for games.
 */
void ULanMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		FInputModeUIOnly MenuInputMode;
		MenuInputMode.SetWidgetToFocus(TakeWidget());
		PlayerController->SetInputMode(MenuInputMode);
		PlayerController->SetShowMouseCursor(true);
	}

	ULanSessionSubsystem* Lan = GetLan();
	if (!Lan)
	{
		StatusText->SetText(NSLOCTEXT("LanMenuWidget", "NoLan", "LAN play is not available."));
		return;
	}

	Lan->OnGamesFound.AddUniqueDynamic(this, &ULanMenuWidget::HandleLanGamesFound);
	Lan->OnStatusChanged.AddUniqueDynamic(this, &ULanMenuWidget::HandleStatusChanged);

	UOnlineSessionSubsystem* Online = GetOnline();
	if (Online)
	{
		Online->OnGamesFound.AddUniqueDynamic(this, &ULanMenuWidget::HandleOnlineGamesFound);
		Online->OnStatusChanged.AddUniqueDynamic(this, &ULanMenuWidget::HandleStatusChanged);
	}

	// Opens the way it was left: showing online games or LAN games.
	if (OnlineToggle && Online)
	{
		OnlineToggle->SetIsChecked(Online->PrefersOnline());
	}

	UpdateTitles();

	NameBox->SetText(FText::FromString(Lan->GetPlayerName()));
	ShowGames(IsOnline() && Online ? Online->GetFoundGames() : Lan->GetFoundGames());

	// After being sent back here, say why, and let the player search again with Refresh.
	const FText LastError = Lan->ConsumeLastError();
	if (!LastError.IsEmpty())
	{
		StatusText->SetText(LastError);
		return;
	}

	FindGames();
}

void ULanMenuWidget::NativeDestruct()
{
	if (ULanSessionSubsystem* Lan = GetLan())
	{
		Lan->OnGamesFound.RemoveDynamic(this, &ULanMenuWidget::HandleLanGamesFound);
		Lan->OnStatusChanged.RemoveDynamic(this, &ULanMenuWidget::HandleStatusChanged);
	}

	if (UOnlineSessionSubsystem* Online = GetOnline())
	{
		Online->OnGamesFound.RemoveDynamic(this, &ULanMenuWidget::HandleOnlineGamesFound);
		Online->OnStatusChanged.RemoveDynamic(this, &ULanMenuWidget::HandleStatusChanged);
	}

	Super::NativeDestruct();
}

void ULanMenuWidget::HandleHostClicked()
{
	SaveName();

	if (IsOnline())
	{
		GetOnline()->HostGame();
	}
	else if (ULanSessionSubsystem* Lan = GetLan())
	{
		Lan->HostGame();
	}
}

void ULanMenuWidget::HandleRefreshClicked()
{
	FindGames();
}

void ULanMenuWidget::FindGames()
{
	if (IsOnline())
	{
		GetOnline()->FindGames();
	}
	else if (ULanSessionSubsystem* Lan = GetLan())
	{
		Lan->FindGames();
	}
}

/**
 * Switches between online and LAN games, and looks for games of the new kind.
 */
void ULanMenuWidget::HandleOnlineToggled(bool bIsChecked)
{
	UOnlineSessionSubsystem* Online = GetOnline();
	ULanSessionSubsystem* Lan = GetLan();
	if (Online)
	{
		Online->SetPrefersOnline(bIsChecked);
	}

	UpdateTitles();

	if (IsOnline())
	{
		ShowGames(Online->GetFoundGames());
	}
	else if (Lan)
	{
		ShowGames(Lan->GetFoundGames());
	}

	FindGames();
}

void ULanMenuWidget::HandleJoinAddressClicked()
{
	if (ULanSessionSubsystem* Lan = GetLan())
	{
		SaveName();
		Lan->JoinByAddress(AddressBox->GetText().ToString());
	}
}

/**
 * Goes back to the main menu. Brings it back on screen unless it is still there underneath.
 */
void ULanMenuWidget::HandleBackClicked()
{
	SaveName();

	APlayerController* PlayerController = GetOwningPlayer();
	const TSubclassOf<UUserWidget> MainMenuClass = GetDefault<UChaosCarnivalSettings>()->MainMenuWidgetClass.LoadSynchronous();

	if (PlayerController && MainMenuClass)
	{
		TArray<UUserWidget*> OpenMenus;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, OpenMenus, MainMenuClass, true);

		UUserWidget* MainMenu = OpenMenus.IsEmpty() ? CreateWidget<UUserWidget>(PlayerController, MainMenuClass) : OpenMenus[0];
		if (MainMenu && !MainMenu->IsInViewport())
		{
			MainMenu->AddToViewport();
		}

		FInputModeUIOnly MenuInputMode;
		if (MainMenu && MainMenu->IsFocusable())
		{
			MenuInputMode.SetWidgetToFocus(MainMenu->TakeWidget());
		}
		PlayerController->SetInputMode(MenuInputMode);
		PlayerController->SetShowMouseCursor(true);
	}

	RemoveFromParent();
}

void ULanMenuWidget::HandleNameCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	SaveName();
}

void ULanMenuWidget::HandleLanGamesFound(const TArray<FLanGameInfo>& Games)
{
	if (!IsOnline())
	{
		ShowGames(Games);
	}
}

void ULanMenuWidget::HandleOnlineGamesFound(const TArray<FLanGameInfo>& Games)
{
	if (IsOnline())
	{
		ShowGames(Games);
	}
}

/**
 * Shows one row per game found, each with its own Join button.
 */
void ULanMenuWidget::ShowGames(const TArray<FLanGameInfo>& Games)
{
	GameList->ClearChildren();

	const TSubclassOf<ULanGameRowWidget> RowClass = GetDefault<UChaosCarnivalSettings>()->LanGameRowWidgetClass.LoadSynchronous();
	if (!RowClass)
	{
		UE_LOG(LogTemp, Error, TEXT("LAN screen: set the LAN Game Row Widget Class in Project Settings > Game > Chaos Carnival > Multiplayer."));
		return;
	}

	for (const FLanGameInfo& Game : Games)
	{
		ULanGameRowWidget* Row = CreateWidget<ULanGameRowWidget>(this, RowClass);
		if (!Row)
		{
			continue;
		}

		Row->SetGame(Game);
		Row->OnJoinClicked.AddUObject(this, &ULanMenuWidget::HandleRowJoinClicked);
		GameList->AddChild(Row);
	}
}

void ULanMenuWidget::HandleStatusChanged(const FText& Status)
{
	StatusText->SetText(Status);
}

void ULanMenuWidget::HandleRowJoinClicked(int32 GameIndex)
{
	SaveName();

	if (IsOnline())
	{
		GetOnline()->JoinGame(GameIndex);
	}
	else if (ULanSessionSubsystem* Lan = GetLan())
	{
		Lan->JoinGame(GameIndex);
	}
}

void ULanMenuWidget::SaveName()
{
	if (ULanSessionSubsystem* Lan = GetLan())
	{
		Lan->SetPlayerName(NameBox->GetText().ToString());

		// Shows the name as it was saved, without characters that are not allowed.
		NameBox->SetText(FText::FromString(Lan->GetPlayerName()));
	}
}

ULanSessionSubsystem* ULanMenuWidget::GetLan() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<ULanSessionSubsystem>() : nullptr;
}

UOnlineSessionSubsystem* ULanMenuWidget::GetOnline() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UOnlineSessionSubsystem>() : nullptr;
}

bool ULanMenuWidget::IsOnline() const
{
	const UOnlineSessionSubsystem* Online = GetOnline();
	if (!Online)
	{
		return false;
	}

	// With a tick box, it decides; without one, the screen shows what the main menu's button opened it for.
	return OnlineToggle ? OnlineToggle->IsChecked() : Online->PrefersOnline();
}

/**
 * Sets the headings to say whether the screen shows LAN or online games, since the main menu's LAN and Online buttons
 * both open this screen.
 */
void ULanMenuWidget::UpdateTitles()
{
	const bool bOnline = IsOnline();

	if (Title)
	{
		Title->SetText(bOnline
			? NSLOCTEXT("LanMenuWidget", "OnlineTitle", "Online")
			: NSLOCTEXT("LanMenuWidget", "LanTitle", "LAN"));
	}

	if (GamesTitle)
	{
		GamesTitle->SetText(bOnline
			? NSLOCTEXT("LanMenuWidget", "OnlineGamesTitle", "Online games")
			: NSLOCTEXT("LanMenuWidget", "LanGamesTitle", "Games on your network"));
	}
}
