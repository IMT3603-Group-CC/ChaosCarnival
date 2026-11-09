#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CarnivalHudWidget.generated.h"

class UWebBrowser;

/**
 * @brief HUD widget that shows hud.html in a Web Browser and keeps it updated.
 *
 * Reads every player's PlayerState on a timer, builds a JSON snapshot and
 * sends it to the page by calling updateHud(...). Make a Blueprint child
 * (WBP_CarnivalHud) that contains a Web Browser named "Browser".
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UCarnivalHudWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** @brief The Web Browser in the Blueprint layout. Must be named "Browser". */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UWebBrowser> Browser;

	/** @brief How often the HUD is refreshed, in seconds. */
	UPROPERTY(EditDefaultsOnly, Category="HUD", meta=(ClampMin="0.05"))
	float RefreshInterval = 0.25f;

	/** @brief Path to the HUD page, relative to the Content folder. */
	UPROPERTY(EditDefaultsOnly, Category="HUD")
	FString HtmlPath = TEXT("UI/HUD/hud.html");

private:
	/** @brief Builds the latest player data and sends it to the page. */
	void RefreshHud();

	/** @brief Collects all players into a JSON string for updateHud(). */
	FString BuildHudJson() const;

	FTimerHandle RefreshTimer;
};