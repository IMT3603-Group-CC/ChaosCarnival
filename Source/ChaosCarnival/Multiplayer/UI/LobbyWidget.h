#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LobbyWidget.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;

/**
 * The lobby screen: who has joined, the host's address for joining by address, and Start (host only) and Leave.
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

	/** Updates the list of players, the Start button and the status text. */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Holds one line per player. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> PlayerList;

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

	/** The size of the players' names in the list. */
	UPROPERTY(EditDefaultsOnly, Category = "Lobby", meta = (ClampMin = "8"))
	int32 PlayerNameSize = 36;

private:
	UFUNCTION()
	void HandleStartClicked();

	UFUNCTION()
	void HandleLeaveClicked();

	/** Rebuilds the list of players when someone joins, leaves or changes name. */
	void UpdatePlayerList();

	/** Updates the Start button and the status text. */
	void UpdateStatus();

	/** True on the host's machine, which runs the lobby. */
	bool IsHost() const;

	/** The names in the list right now, to notice when they change. */
	FString ShownPlayers;
};
