#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "ChaosCarnivalSettings.generated.h"

class UHudPanelWidget;

/**
 * @brief Game balance values and HUD setup, editable in Project Settings > Game > Chaos Carnival.
 * Saved to DefaultGame.ini so the whole team shares them.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Chaos Carnival"))
class CHAOSCARNIVAL_API UChaosCarnivalSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UChaosCarnivalSettings();

	/** @brief Health every player starts a match with. */
	UPROPERTY(Config, EditAnywhere, Category="Health", meta=(ClampMin="1"))
	int32 MaxHealth = 100;

	/**
	 * @brief Panel with the skip item, use item and spin buttons. Leave empty to play without it.
	 * The HUD creates every panel set here; see Source/ChaosCarnival/UI/Panels/README.md.
	 */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> ActionPanelClass;

	/** @brief Panel showing the player's item slots. Leave empty to play without it. */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> InventoryPanelClass;

	/** @brief Panel for choosing a path where the board splits. Leave empty to play without it. */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> PathDecisionPanelClass;

	/**
	 * @brief Panel where the spinning player picks one of the rolled slot values. Needed while the TurnManager's
	 * Use Umg Slot Choice is on, otherwise players have nowhere to pick (only the server's key tester can).
	 */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> SlotChoicePanelClass;

	/** @brief Panel for buying items on a shop tile. Leave empty to play without it. */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> ShopPanelClass;
};