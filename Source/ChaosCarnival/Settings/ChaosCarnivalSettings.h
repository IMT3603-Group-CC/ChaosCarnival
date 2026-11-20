#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "ChaosCarnivalSettings.generated.h"

class UHudPanelWidget;
class ULanGameRowWidget;
class ULanMenuWidget;
class ULobbyWidget;
class UUserWidget;
class UWorld;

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

	/**
	 * @brief The in-game menu opened with Esc (resume, settings, leave, quit). Should be a UPauseMenuWidget.
	 * Leave empty to play without it. Drawn above the other panels and the shop.
	 */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> PauseMenuPanelClass;

	/** @brief The main menu level. Players return here when they leave a LAN game or lose the connection. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer")
	TSoftObjectPtr<UWorld> MainMenuMap;

	/** @brief The lobby level, where players wait for the host to start a LAN game. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer")
	TSoftObjectPtr<UWorld> LobbyMap;

	/** @brief The board level a LAN game is played on. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer")
	TSoftObjectPtr<UWorld> BoardMap;

	/** @brief The main menu widget, shown again when a player goes back from the LAN screen. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer")
	TSoftClassPtr<UUserWidget> MainMenuWidgetClass;

	/** @brief The LAN screen: host a game, or find and join one. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer")
	TSoftClassPtr<ULanMenuWidget> LanMenuWidgetClass;

	/** @brief One game in the LAN screen's list of games. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer")
	TSoftClassPtr<ULanGameRowWidget> LanGameRowWidgetClass;

	/** @brief The lobby screen. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer")
	TSoftClassPtr<ULobbyWidget> LobbyWidgetClass;
};