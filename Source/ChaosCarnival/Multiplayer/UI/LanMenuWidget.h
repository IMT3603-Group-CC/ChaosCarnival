#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Multiplayer/LanSessionSubsystem.h"
#include "Types/SlateEnums.h"
#include "LanMenuWidget.generated.h"

class UButton;
class UEditableTextBox;
class UPanelWidget;
class UTextBlock;

/**
 * The LAN screen: type a name, host a game, or join one from the list of games found on the network or by address.
 *
 * Opened from the main menu's Multiplayer button, and by itself when a player is sent back to the main menu
 * because something went wrong, to say what. Make a Widget Blueprint child (WBP_LanMenu) with widgets named as below.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API ULanMenuWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** Connects the buttons and the LAN session's messages. */
	virtual void NativeOnInitialized() override;

	/** Takes the mouse, then shows what went wrong last time or looks for games. */
	virtual void NativeConstruct() override;

	virtual void NativeDestruct() override;

	/** The player's name, shown in the lobby and on the board. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UEditableTextBox> NameBox;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> HostButton;

	/** Holds one row per game found. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> GameList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> RefreshButton;

	/** The host's address, for joining when the game is not found by itself. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UEditableTextBox> AddressBox;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> JoinAddressButton;

	/** "Looking for games...", "No games found.", or what went wrong. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;

	/** Back to the main menu. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> BackButton;

private:
	UFUNCTION()
	void HandleHostClicked();

	UFUNCTION()
	void HandleRefreshClicked();

	UFUNCTION()
	void HandleJoinAddressClicked();

	UFUNCTION()
	void HandleBackClicked();

	UFUNCTION()
	void HandleNameCommitted(const FText& Text, ETextCommit::Type CommitMethod);

	UFUNCTION()
	void HandleGamesFound(const TArray<FLanGameInfo>& Games);

	UFUNCTION()
	void HandleStatusChanged(const FText& Status);

	/**
	 * Joins a game from the list.
	 *
	 * @param GameIndex The game's Index from the search
	 */
	void HandleRowJoinClicked(int32 GameIndex);

	/** Remembers the name in the name box, before hosting or joining. */
	void SaveName();

	ULanSessionSubsystem* GetLan() const;
};
