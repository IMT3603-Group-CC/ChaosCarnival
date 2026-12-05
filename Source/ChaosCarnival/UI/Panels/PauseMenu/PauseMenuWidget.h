#pragma once

#include "CoreMinimal.h"
#include "UI/Panels/HudPanelWidget.h"
#include "PauseMenuWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * @brief The in-game menu opened with Esc: Resume, Settings, Leave game and Quit to desktop.
 *
 * The game keeps running while the menu is open. This is a LAN game, so pausing would freeze every player
 * (or do nothing on clients). The menu only covers the screen and shows the cursor.
 *
 * Make a Widget Blueprint with this class as parent (WBP_PauseMenu) that contains:
 * - Buttons named "ResumeButton", "SettingsButton", "LeaveButton" and "QuitButton"
 * - optionally a Text Block named "LeaveButtonText" (the Leave button's label), used for the host's confirmation
 * Register it as Pause Menu Panel Class in Project Settings > Game > Chaos Carnival > HUD | Panels.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UPauseMenuWidget : public UHudPanelWidget
{
	GENERATED_BODY()

public:
	UPauseMenuWidget(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief What Esc does: closes the settings screen if it is open, otherwise opens or closes the menu.
	 */
	UFUNCTION(BlueprintCallable, Category="Pause Menu")
	void TogglePauseMenu();

	/** @brief Closes the settings screen (if open) and the menu. */
	UFUNCTION(BlueprintCallable, Category="Pause Menu")
	void Resume();

	/** @brief Opens the settings screen and hides the menu until it closes. Its Back button returns to the menu. */
	UFUNCTION(BlueprintCallable, Category="Pause Menu")
	void OpenSettings();

	/** @brief Closes the settings screen if it is open. */
	UFUNCTION(BlueprintCallable, Category="Pause Menu")
	void CloseSettings();

	/** @brief True while the settings screen opened from this menu is on the screen. */
	UFUNCTION(BlueprintPure, Category="Pause Menu")
	bool IsSettingsOpen() const;

	/**
	 * @brief Leaves the game and goes back to the main menu, right away.
	 * If this machine is the host, the game ends for everyone. The Leave button asks the host to click twice first.
	 */
	UFUNCTION(BlueprintCallable, Category="Pause Menu")
	void LeaveGame();

	/** @brief Closes the game. */
	UFUNCTION(BlueprintCallable, Category="Pause Menu")
	void QuitToDesktop();

	/** @brief True if this machine hosts the game (or plays alone), so leaving ends the game for everyone. */
	UFUNCTION(BlueprintPure, Category="Pause Menu")
	bool IsHost() const;

protected:
	/** @brief Listens for clicks on the buttons and remembers the Leave button's label. */
	virtual void NativeOnInitialized() override;

	/** @brief Closes the settings screen and stops the leave confirmation timer. */
	virtual void NativeDestruct() override;

	/** @brief The settings screen. Defaults to /Game/UI/SettingsMenu/SettingsMenu. */
	UPROPERTY(EditDefaultsOnly, Category="Pause Menu")
	TSoftClassPtr<UUserWidget> SettingsMenuClass =
		TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/UI/SettingsMenu/SettingsMenu.SettingsMenu_C")));

	/** @brief Seconds the host has to click Leave a second time. */
	UPROPERTY(EditDefaultsOnly, Category="Pause Menu", meta=(ClampMin="0.5"))
	float HostLeaveConfirmSeconds = 3.f;

	/** @brief Shown on the Leave button after the host's first click. */
	UPROPERTY(EditDefaultsOnly, Category="Pause Menu")
	FText HostLeaveConfirmText;

	/** @brief Must be named "ResumeButton". */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Pause Menu")
	TObjectPtr<UButton> ResumeButton;

	/** @brief Must be named "SettingsButton". */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Pause Menu")
	TObjectPtr<UButton> SettingsButton;

	/** @brief Must be named "LeaveButton". */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Pause Menu")
	TObjectPtr<UButton> LeaveButton;

	/** @brief Must be named "QuitButton". */
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly, Category="Pause Menu")
	TObjectPtr<UButton> QuitButton;

	/** @brief Optional. The Leave button's label, replaced by HostLeaveConfirmText while the host must confirm. */
	UPROPERTY(meta=(BindWidgetOptional), BlueprintReadOnly, Category="Pause Menu")
	TObjectPtr<UTextBlock> LeaveButtonText;

	/**
	 * @brief Z-order of the settings screen. Must stay above the menu (AChaosCarnivalHUD::PauseMenuZOrder, 120),
	 * or the menu covers it and takes its clicks.
	 */
	static constexpr int32 SettingsZOrder = 130;

private:
	UFUNCTION()
	void HandleResumeClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleLeaveClicked();

	UFUNCTION()
	void HandleQuitClicked();

	/** @brief Puts the Leave button's label back and forgets the host's first click. */
	void ResetLeaveConfirmation();

	/** @brief Called when the settings screen leaves the screen, e.g. through its own Back button. */
	void HandleSettingsDestructed(UUserWidget* DestructedWidget);

	/** @brief Shows the menu again after the settings screen closes, if the menu is still open. */
	void RestoreAfterSettings();

	/** @brief The settings screen opened from this menu, if any. */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> SettingsWidget;

	/** @brief The Leave button's label from the Widget Blueprint. */
	FText DefaultLeaveText;

	/** @brief True after the host's first Leave click, until the timer runs out or the menu closes. */
	bool bLeaveConfirmArmed = false;

	FTimerHandle LeaveConfirmTimer;
};
