#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MultiplayerButtonWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * The main menu's Multiplayer button: opens the LAN screen in place of the main menu.
 *
 * A widget of its own, so the main menu only needs the button placed in it, without changes to its graph.
 * Make a Widget Blueprint child (WBP_MultiplayerButton) with a Button named "OpenButton".
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UMultiplayerButtonWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** Listens for clicks on OpenButton. */
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> OpenButton;

	/** Optional: the button's text. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Label;

private:
	/** Opens the LAN screen and removes the menu this button is in, the same way Play! opens the player selection. */
	UFUNCTION()
	void HandleOpenClicked();
};
