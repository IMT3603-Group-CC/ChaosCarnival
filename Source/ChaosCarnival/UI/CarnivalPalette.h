#pragma once

#include "CoreMinimal.h"

// The carnival palette, the same colours as the player characters' materials.
// Shared here rather than copied into each .cpp: copies in anonymous namespaces
// collide when unity builds (packaging) put two of those files in one translation unit.
namespace CarnivalPalette
{
	inline const FLinearColor Crimson(0.42f, 0.012f, 0.035f);
	inline const FLinearColor AgedIvory(0.81f, 0.71f, 0.52f);
	inline const FLinearColor TarnishedGold(0.69f, 0.35f, 0.065f);
	inline const FLinearColor MidnightPurple(0.13f, 0.023f, 0.25f);
}
