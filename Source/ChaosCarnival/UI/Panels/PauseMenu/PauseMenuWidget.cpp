#include "UI/Panels/PauseMenu/PauseMenuWidget.h"
#include "Multiplayer/LanSessionSubsystem.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "PauseMenu"

UPauseMenuWidget::UPauseMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bTakesMouseInput = true;
	bStartVisible = false;
	HostLeaveConfirmText = LOCTEXT("HostLeaveConfirm", "Click again: ends the game for everyone");
}

void UPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (ResumeButton)
	{
		ResumeButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleResumeClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleSettingsClicked);
	}
	if (LeaveButton)
	{
		LeaveButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleLeaveClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleQuitClicked);
	}
	if (LeaveButtonText)
	{
		DefaultLeaveText = LeaveButtonText->GetText();
	}
}

void UPauseMenuWidget::NativeDestruct()
{
	CloseSettings();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LeaveConfirmTimer);
	}
	Super::NativeDestruct();
}

void UPauseMenuWidget::TogglePauseMenu()
{
	if (IsSettingsOpen())
	{
		CloseSettings();
		return;
	}

	if (IsPanelShown())
	{
		Resume();
	}
	else
	{
		ResetLeaveConfirmation();
		ShowPanel();
	}
}

void UPauseMenuWidget::Resume()
{
	CloseSettings();
	ResetLeaveConfirmation();
	HidePanel();
}

void UPauseMenuWidget::OpenSettings()
{
	if (IsSettingsOpen())
	{
		return;
	}

	UClass* WidgetClass = SettingsMenuClass.LoadSynchronous();
	if (!WidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("PauseMenuWidget: could not load settings menu class %s."), *SettingsMenuClass.ToString());
		return;
	}

	SettingsWidget = CreateWidget<UUserWidget>(GetOwningPlayer(), WidgetClass);
	if (SettingsWidget)
	{
		// The settings screen's own Back button removes it without telling the menu, so listen for that.
		SettingsWidget->OnNativeDestruct.AddUObject(this, &UPauseMenuWidget::HandleSettingsDestructed);
		SettingsWidget->AddToViewport(SettingsZOrder);

		// Hide the menu while settings is open. Only hidden, not hidden as a panel: the menu keeps
		// its UI input request so the mouse stays free.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UPauseMenuWidget::CloseSettings()
{
	if (SettingsWidget)
	{
		UUserWidget* Closing = SettingsWidget;
		SettingsWidget = nullptr;
		Closing->OnNativeDestruct.RemoveAll(this);
		Closing->RemoveFromParent();
	}
	RestoreAfterSettings();
}

void UPauseMenuWidget::HandleSettingsDestructed(UUserWidget* DestructedWidget)
{
	if (DestructedWidget != SettingsWidget)
	{
		return;
	}
	DestructedWidget->OnNativeDestruct.RemoveAll(this);
	SettingsWidget = nullptr;
	RestoreAfterSettings();
}

void UPauseMenuWidget::RestoreAfterSettings()
{
	// Show the menu again if it is still open; the same visibility as UHudPanelWidget::ShowPanel.
	if (IsPanelShown())
	{
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
}

bool UPauseMenuWidget::IsSettingsOpen() const
{
	// The settings screen's own Back button removes it without telling the menu.
	return SettingsWidget && SettingsWidget->IsInViewport();
}

void UPauseMenuWidget::LeaveGame()
{
	const UGameInstance* GameInstance = GetGameInstance();
	ULanSessionSubsystem* Lan = GameInstance ? GameInstance->GetSubsystem<ULanSessionSubsystem>() : nullptr;
	if (!Lan)
	{
		UE_LOG(LogTemp, Warning, TEXT("PauseMenuWidget: no LanSessionSubsystem, cannot leave the game."));
		return;
	}
	Lan->LeaveGame();
}

void UPauseMenuWidget::QuitToDesktop()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

bool UPauseMenuWidget::IsHost() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

void UPauseMenuWidget::HandleResumeClicked()
{
	Resume();
}

void UPauseMenuWidget::HandleSettingsClicked()
{
	OpenSettings();
}

void UPauseMenuWidget::HandleLeaveClicked()
{
	// A client leaving only takes themselves out; the host ends the game for everyone, so they click twice.
	if (!IsHost() || bLeaveConfirmArmed)
	{
		ResetLeaveConfirmation();
		LeaveGame();
		return;
	}

	bLeaveConfirmArmed = true;
	if (LeaveButtonText)
	{
		LeaveButtonText->SetText(HostLeaveConfirmText);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			LeaveConfirmTimer, this, &UPauseMenuWidget::ResetLeaveConfirmation, HostLeaveConfirmSeconds, false);
	}
}

void UPauseMenuWidget::HandleQuitClicked()
{
	QuitToDesktop();
}

void UPauseMenuWidget::ResetLeaveConfirmation()
{
	bLeaveConfirmArmed = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LeaveConfirmTimer);
	}
	if (LeaveButtonText)
	{
		LeaveButtonText->SetText(DefaultLeaveText);
	}
}

#undef LOCTEXT_NAMESPACE
