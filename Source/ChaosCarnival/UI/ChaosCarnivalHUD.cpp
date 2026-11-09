#include "ChaosCarnivalHUD.h"
#include "CarnivalHudWidget.h"
#include "GameFramework/PlayerController.h"

/**
 * @brief Loads the HUD widget class and adds the widget to the screen.
 */
void AChaosCarnivalHUD::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PC = GetOwningPlayerController();
	UClass* WidgetClass = HudWidgetClass.LoadSynchronous();
	if (!PC || !WidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("ChaosCarnivalHUD: no player controller or HUD widget class found."));
		return;
	}

	HudWidget = CreateWidget<UCarnivalHudWidget>(PC, WidgetClass);
	if (HudWidget)
	{
		HudWidget->AddToViewport();
	}
}