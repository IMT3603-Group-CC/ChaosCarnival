#pragma once

#include "CoreMinimal.h"

/**
 * The carnival palette, the same colours as the player characters' materials.
 * Shared by the UI built in code (the tent curtain and the lobby slabs), so the colours match and are defined once.
 */
namespace CarnivalPalette
{
	inline const FLinearColor Crimson(0.42f, 0.012f, 0.035f);
	inline const FLinearColor AgedIvory(0.81f, 0.71f, 0.52f);
	inline const FLinearColor TarnishedGold(0.69f, 0.35f, 0.065f);
}
