#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ChaosCarnivalHUD.generated.h"

class UCarnivalHudWidget;

/**
 * @brief Creates the UMG HUD widget (player cards) for the local player.
 * Unreal spawns one HUD per local player, so each player gets their own.
 */
UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalHUD : public AHUD
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;

	/** @brief The widget Blueprint to show. Defaults to /Game/UI/HUD/WBP_CarnivalHud. */
	UPROPERTY(EditDefaultsOnly, Category="HUD")
	TSoftClassPtr<UCarnivalHudWidget> HudWidgetClass =
		TSoftClassPtr<UCarnivalHudWidget>(FSoftObjectPath(TEXT("/Game/UI/HUD/WBP_CarnivalHud.WBP_CarnivalHud_C")));

	UPROPERTY(Transient)
	TObjectPtr<UCarnivalHudWidget> HudWidget;
};