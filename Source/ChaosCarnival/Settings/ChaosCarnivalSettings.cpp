#include "ChaosCarnivalSettings.h"

#include "Multiplayer/UI/LanGameRowWidget.h"
#include "Multiplayer/UI/LanMenuWidget.h"
#include "Multiplayer/UI/LobbyWidget.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"

UChaosCarnivalSettings::UChaosCarnivalSettings()
{
	CategoryName = TEXT("Game");
	SectionName = TEXT("Chaos Carnival");

	// Multiplayer defaults, so LAN play works without any config. Change them in the project settings.
	MainMenuMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/UI/MainMenu/MainMenuMap.MainMenuMap")));
	LobbyMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/L_Lobby.L_Lobby")));
	BoardMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/FAB/Maps/RPGTinyFantasyForest/MP_Island.MP_Island")));
	MainMenuWidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/UI/MainMenu/MainMenu.MainMenu_C")));
	LanMenuWidgetClass = TSoftClassPtr<ULanMenuWidget>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/WBP_LanMenu.WBP_LanMenu_C")));
	LanGameRowWidgetClass = TSoftClassPtr<ULanGameRowWidget>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/WBP_LanGameRow.WBP_LanGameRow_C")));
	LobbyWidgetClass = TSoftClassPtr<ULobbyWidget>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/WBP_Lobby.WBP_Lobby_C")));
}