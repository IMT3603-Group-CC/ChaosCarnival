#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "ChaosCarnivalSettings.generated.h"

class UAnimSequence;
class UHudPanelWidget;
class ULanGameRowWidget;
class ULanMenuWidget;
class ULobbyWidget;
class USkeletalMesh;
class USoundBase;
class UTexture2D;
class UUserWidget;
class UWorld;

/**
 * @brief One character a player can be shown as: a model, the animations made for its skeleton and a HUD portrait.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FPlayerCharacterOption
{
	GENERATED_BODY()

	/** @brief Name shown to players, e.g. "Jinx". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	FText DisplayName;

	/** @brief The model. Its origin should be at the feet, facing +Y like most Unreal character models; it is turned to face the pawn's +X. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	/** @brief Played while the player stands still. Must use the model's skeleton. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	TSoftObjectPtr<UAnimSequence> IdleAnimation;

	/** @brief Played while the player moves across the board. Must use the model's skeleton. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	TSoftObjectPtr<UAnimSequence> MovingAnimation;

	/**
	 * @brief Played while a minigame pawn moves fast, like running on the Shrinking Carousel. Must use the model's skeleton.
	 * Leave empty to keep walking at any speed.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	TSoftObjectPtr<UAnimSequence> RunAnimation;

	/**
	 * @brief Played once when a minigame pawn shoves, like on the Shrinking Carousel. Must use the model's skeleton.
	 * Leave empty to shove without it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	TSoftObjectPtr<UAnimSequence> PushAnimation;

	/** @brief The face on the player's HUD card. Leave empty to show the player's initials instead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	TSoftObjectPtr<UTexture2D> Portrait;

	/**
	 * @brief An easter egg character: never given out at random. In the lobby, only a player who has typed the secret
	 * code (up, up, down, down, left, right, left, right) can pick it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character")
	bool bSecret = false;
};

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

	/** When set, every board minigame event selects this level. Clear to resume the board's rotation. */
	UPROPERTY(Config, EditAnywhere, Category="Minigames")
	TSoftObjectPtr<UWorld> MinigameLevelOverride;

	/**
	 * @brief The end-of-match show (the cannon), loaded on every player's machine when the match ends.
	 * Its first Camera Actor becomes everyone's view. Leave empty to show nothing.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Results")
	TSoftObjectPtr<UWorld> EndShowLevel;

	/**
	 * @brief Music looped on the board, on every machine. It fades out when a minigame starts and starts again
	 * from the beginning when the game returns to the board. Tick Looping on the Sound Wave. Leave empty for no music.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Audio")
	TSoftObjectPtr<USoundBase> BoardMusic;

	/**
	 * @brief Music looped in the main menu and the lobby (Main Menu Map and Lobby Map, under Multiplayer). It carries on
	 * between the two and fades out when any other level opens. Tick Looping on the Sound Wave. Leave empty for no music.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Audio")
	TSoftObjectPtr<USoundBase> MainMenuMusic;

	/** @brief Seconds the board and main menu music take to fade in and out. */
	UPROPERTY(Config, EditAnywhere, Category="Audio", meta=(ClampMin="0", Units="s"))
	float MusicFadeTime = 1.0f;

	/** @brief Health every player starts a match with. */
	UPROPERTY(Config, EditAnywhere, Category="Health", meta=(ClampMin="1"))
	int32 MaxHealth = 100;

	/**
	 * @brief Characters players are shown as. Each player in a match gets a different one, picked at random from the
	 * ones that aren't secret. With more players than characters, characters are reused.
	 * Leave empty to keep the pawn Blueprint's own model.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Players", meta=(TitleProperty="DisplayName"))
	TArray<FPlayerCharacterOption> PlayerCharacters;

	/**
	 * @brief Gets a character from PlayerCharacters.
	 * @param CharacterIndex Index into PlayerCharacters.
	 * @return The character, or null if the index is out of range.
	 */
	static const FPlayerCharacterOption* GetPlayerCharacter(int32 CharacterIndex);

	/**
	 * @brief The characters that can be given out at random: all of PlayerCharacters except the secret ones.
	 * @return Indexes into PlayerCharacters, in order.
	 */
	static TArray<int32> GetOpenCharacters();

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
	 * @brief Shows the current round, e.g. "Round: 3/10". Leave empty to play without it.
	 * Tick Start Visible and untick Takes Mouse Input in its Class Defaults, so it is always on screen.
	 */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> RoundCounterPanelClass;

	/**
	 * @brief The in-game menu opened with Esc (resume, settings, leave, quit). Should be a UPauseMenuWidget.
	 * Leave empty to play without it. Drawn above the other panels and the shop.
	 */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> PauseMenuPanelClass;

	/**
	 * @brief Ready-up screen shown before every minigame, with its picture and tutorial text.
	 * Must be set: minigames only start once every player has clicked its Ready button.
	 */
	UPROPERTY(Config, EditAnywhere, Category="HUD|Panels")
	TSoftClassPtr<UHudPanelWidget> MinigameReadyPanelClass;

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

	/**
	 * @brief The online server's host name or IP address (the ChaosCarnival-Server, run with Docker), without http://.
	 * Online games are hosted and listed there, and their traffic goes through its relay.
	 * Override it for one run with -OnlineServer=host[:port].
	 */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer|Online")
	FString OnlineServerAddress;

	/** @brief The TCP port of the online server's HTTP API. Its UDP ports are given out by the server itself. */
	UPROPERTY(Config, EditAnywhere, Category="Multiplayer|Online", meta=(ClampMin="1", ClampMax="65535"))
	int32 OnlineApiPort = 8080;
};
