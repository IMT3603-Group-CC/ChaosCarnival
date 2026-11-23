#pragma once

#include "CoreMinimal.h"

class UItemDefinition;
class UWidget;
class UWidgetTree;

namespace ItemIconUI
{
	/**
	 * @brief Puts the item's icon to the left of Content, for widgets built in code (the shop and the item use screen).
	 * @param Tree The widget tree of the widget being built.
	 * @param Item The item whose Icon is shown.
	 * @param Content What goes next to the icon, usually the item's text.
	 * @param IconSize Width and height of the icon on screen.
	 * @return A row with the icon and Content, or Content itself if the item has no icon.
	 */
	CHAOSCARNIVAL_API UWidget* WithIcon(UWidgetTree& Tree, const UItemDefinition* Item, UWidget* Content, float IconSize);
}
