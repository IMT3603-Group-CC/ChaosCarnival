#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "LobbyWidget.generated.h"

class IInputProcessor;
class UButton;
class UWidget;
class UPanelWidget;
class UTextBlock;

/**
 * The lobby screen, over the lobby scene: the host's address for joining by address, the status, the number of
 * rounds and Start (host only), and Leave. Who has joined and their characters are shown on the slabs in the scene
 * (ALobbySlab).
 *
 * The lobby player controller shows it on each player's own machine. Everything is read every frame
 * from the lobby's players, so the screen never needs to be told about changes.
 * Make a Widget Blueprint child (WBP_Lobby) with widgets named as below.
 *
 * While it is open it listens for the secret code (up, up, down, down, left, right, left, right on the arrow keys
 * or the d-pad), which lets the player pick the secret characters.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API ULobbyWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** The secret code, in the order it is typed. */
	static const TArray<FKey>& GetSecretCode();

	/**
	 * Adds a pressed key to the keys typed so far, and checks whether they end with the secret code.
	 * The d-pad counts as the arrow keys.
	 *
	 * @param TypedKeys The latest keys typed, oldest first. Only as many as the code is long are kept.
	 * @param Key The key just pressed
	 * @return true if the secret code was just completed. The typed keys are cleared then, to start again.
	 */
	static bool AddSecretCodeKey(TArray<FKey>& TypedKeys, const FKey& Key);

protected:
	/** Connects the buttons, and shows the host's address on the host's screen. */
	virtual void NativeOnInitialized() override;

	/** Starts listening for the secret code. */
	virtual void NativeConstruct() override;

	/** Stops listening for the secret code. */
	virtual void NativeDestruct() override;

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

	/**
	 * Only shown to the host: how many rounds the game lasts. Each press steps to the next choice, 10, 15, 20, then
	 * 10 again. Optional: without one, a button styled like the Start button is made just before it.
	 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> RoundsButton;

	/** "Rounds: 15", on RoundsButton. Made with the button when the Widget Blueprint has no RoundsButton. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoundsText;

	/** "Waiting for players..." or "Waiting for Simen to start...". */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;

private:
	UFUNCTION()
	void HandleStartClicked();

	UFUNCTION()
	void HandleLeaveClicked();

	UFUNCTION()
	void HandleRoundsClicked();

	/**
	 * Makes RoundsButton, with RoundsText on it, when the Widget Blueprint has none: styled like the Start button,
	 * and put just before it in the same row (in the same kind of Size Box, if Start has one).
	 */
	void CreateRoundsButton();

	/** How many rounds the game the host is setting up lasts, as everyone in the lobby sees it. */
	int32 GetRoundCount() const;

	/** Updates the Start button and the status text. */
	void UpdateStatus();

	/** True on the host's machine, which runs the lobby. */
	bool IsHost() const;

	friend class FLobbySecretCodeListener;
	friend class FLobbyRoundsTest;

	/**
	 * A key was pressed anywhere while the lobby is open. Asks the server for the secret characters
	 * once the keys typed in this lobby's window end with the secret code.
	 */
	void HandleKeyPressed(const FKey& Key);

	/**
	 * Hears every key press, before any widget does, so the code works wherever the keyboard focus is
	 * (clicking the slab arrows or the scene moves it off this screen).
	 */
	TSharedPtr<IInputProcessor> SecretCodeListener;

	/** The latest keys typed, for the secret code. */
	TArray<FKey> TypedKeys;
};
