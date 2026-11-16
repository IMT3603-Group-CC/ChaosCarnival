#include "MultiplayerButtonWidget.h"

#include "Multiplayer/LanSessionSubsystem.h"
#include "Components/Button.h"
#include "Engine/GameInstance.h"

void UMultiplayerButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	OpenButton->OnClicked.AddDynamic(this, &UMultiplayerButtonWidget::HandleOpenClicked);
}

/**
 * Opens the LAN screen and removes the menu this button is in.
 */
void UMultiplayerButtonWidget::HandleOpenClicked()
{
	const UGameInstance* GameInstance = GetGameInstance();
	ULanSessionSubsystem* Lan = GameInstance ? GameInstance->GetSubsystem<ULanSessionSubsystem>() : nullptr;
	if (!Lan)
	{
		return;
	}

	Lan->ShowLanMenu(GetOwningPlayer());

	// This button sits inside the main menu's widget tree, so the main menu is the first widget around it.
	if (UUserWidget* Menu = GetTypedOuter<UUserWidget>())
	{
		Menu->RemoveFromParent();
	}
}
