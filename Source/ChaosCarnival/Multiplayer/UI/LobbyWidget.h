#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LobbyWidget.generated.h"

class UButton;
class UWidget;
class UPanelWidget;
class UTextBlock;

/**
 * The lobby screen, over the lobby scene: the host's address for joining by address, the status, and Start
 * (host only) and Leave. Who has joined and their characters are shown on the slabs in the scene (ALobbySlab).
 *
 * The lobby player controller shows it on each player's own machine. Everything is read every frame
 * from the lobby's players, so the screen never needs to be told about changes.
 * Make a Widget Blueprint child (WBP_Lobby) with widgets named as below.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API ULobbyWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** Connects the buttons, and shows the host's address on the host's screen. */
	virtual void NativeOnInitialized() override;

	/** Updates the Start button and the status text. */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** The old list of players. Hidden: the players' names are shown on their slabs now. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> PlayerList;

	/** A full-screen picture behind the screen. Hidden, so the lobby scene shows through. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Background;

	/** A big "Lobby" heading. Hidden: the scene makes it clear where the players are. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Title;

	/** "Others can join with: 192.168.1.23". Hidden for the players who joined. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AddressText;

	/** Only shown to the host, and only clickable with two to four players. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> StartButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> LeaveButton;

	/** "Waiting for players..." or "Waiting for Simen to start...". */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;

private:
	UFUNCTION()
	void HandleStartClicked();

	UFUNCTION()
	void HandleLeaveClicked();

	/** Updates the Start button and the status text. */
	void UpdateStatus();

	/** True on the host's machine, which runs the lobby. */
	bool IsHost() const;
};
