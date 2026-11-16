#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Multiplayer/LanSessionSubsystem.h"
#include "LanGameRowWidget.generated.h"

class UButton;
class UTextBlock;

/** Fired when the player clicks Join on a game. The int32 is the game's Index from the search. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLanGameJoinClicked, int32);

/**
 * One game in the LAN screen's list: "Simen's game · 2/4 players · 12 ms" with a Join button.
 *
 * Make a Widget Blueprint child (WBP_LanGameRow) with a Text Block named "InfoText" and a Button named "JoinButton".
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API ULanGameRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Shows a game in this row.
	 *
	 * @param NewGame The game to show
	 */
	void SetGame(const FLanGameInfo& NewGame);

	/** Fired with the game's Index when Join is clicked. */
	FOnLanGameJoinClicked OnJoinClicked;

protected:
	/** Listens for clicks on JoinButton. */
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> InfoText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> JoinButton;

private:
	UFUNCTION()
	void HandleJoinClicked();

	FLanGameInfo Game;
};
