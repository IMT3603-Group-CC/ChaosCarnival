#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UI/Panels/HudPanelWidget.h"
#include "ChaosCarnivalHUD.generated.h"

class UCarnivalHudWidget;
class USabotageFeedWidget;
class ABoardMonsterManager;

/**
 * @brief Creates the UMG HUD widget (player cards) and the interactive HUD panels for the local player.
 * Unreal spawns one HUD per local player, so each player gets their own.
 *
 * The panels are the classes set in Project Settings > Game > Chaos Carnival > HUD | Panels.
 * Each one is created once, hidden, on top of the player cards. See UI/Panels/README.md.
 */
UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalHUD : public AHUD
{
	GENERATED_BODY()

public:
	/**
	 * @brief Finds the panel of this class (or a subclass of it) that the HUD created.
	 * @param PanelClass The panel class to look for, e.g. the inventory panel's Widget Blueprint.
	 * @return The panel, or null if that class is not set in the project settings.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure=false, Category="HUD|Panels", meta=(DeterminesOutputType="PanelClass"))
	UHudPanelWidget* FindPanelByClass(TSubclassOf<UHudPanelWidget> PanelClass) const;

	/**
	 * @brief C++ version of FindPanelByClass, e.g. GetPanel<UInventoryPanelWidget>().
	 * @return The panel of class T, or null if none was created.
	 */
	/**
	 * @brief Shows what an item did on the sabotage feed, coloured for this player: red if it hit them, green if they caused it.
	 * @param By The player who caused it, or null.
	 * @param To The player it happened to, or null.
	 */
	void ShowSabotageMessage(const APlayerState* By, const APlayerState* To, const FText& Message, bool bMonsterMessage);
	void RefreshMonsterStatus();
	TWeakObjectPtr<ABoardMonsterManager> MonsterManager;

	/**
	 * @brief Takes the player cards and the sabotage feed off the screen, for the end-of-match show.
	 * The panels stay, since they are hidden unless needed, so the pause menu still works.
	 */
	UFUNCTION(BlueprintCallable, Category="HUD")
	void HideBoardHud();

	template <typename T>
	T* GetPanel() const
	{
		static_assert(std::is_base_of_v<UHudPanelWidget, T>, "GetPanel only finds HUD panels.");
		return Cast<T>(FindPanelByClass(T::StaticClass()));
	}

protected:
	virtual void DrawHUD() override;
	virtual void BeginPlay() override;

	/** @brief Removes the panels from the screen. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** @brief The widget Blueprint to show. Defaults to /Game/UI/HUD/WBP_CarnivalHud. */
	UPROPERTY(EditDefaultsOnly, Category="HUD")
	TSoftClassPtr<UCarnivalHudWidget> HudWidgetClass =
		TSoftClassPtr<UCarnivalHudWidget>(FSoftObjectPath(TEXT("/Game/UI/HUD/WBP_CarnivalHud.WBP_CarnivalHud_C")));

	UPROPERTY(Transient)
	TObjectPtr<UCarnivalHudWidget> HudWidget;

	/** @brief Lists what items did to whom, at the top of the screen. Built in code, so it needs no Widget Blueprint. */
	UPROPERTY(Transient)
	TObjectPtr<USabotageFeedWidget> SabotageFeed;

	/** @brief Z-order of the sabotage feed: above the panels, below the shop (50) so it doesn't cover it. */
	static constexpr int32 SabotageFeedZOrder = 20;

	/** @brief The panels created from the project settings, in settings order. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UHudPanelWidget>> Panels;

	/** @brief Z-order of the panels on the screen, above the player cards (0). */
	static constexpr int32 PanelZOrder = 10;

	/**
	 * @brief Z-order of the minigame ready-up panel. It shows while the tent curtain is closed for the minigame
	 * (UTentCurtainComponent::ZOrder, 100), so it goes on top of it.
	 */
	static constexpr int32 ReadyPanelZOrder = 110;

	/** @brief Z-order of the pause menu, above everything else: the panels, the shop (50), the tent curtain (100) and the ready-up panel. */
	static constexpr int32 PauseMenuZOrder = 120;

private:
	/** @brief Creates and adds one panel per class set in the project settings. Unset classes are skipped. */
	void CreatePanels(APlayerController* PC);

	/**
	 * @brief Creates one panel, adds it to the screen and to Panels.
	 * @param SoftPanelClass The class from the project settings. Does nothing if it is not set.
	 * @param ZOrder Where the panel is drawn; higher is on top.
	 */
	void CreatePanel(APlayerController* PC, const TSoftClassPtr<UHudPanelWidget>& SoftPanelClass, int32 ZOrder);
};
