// Copyright Epic Games, Inc. All Rights Reserved.

#include "UtilityItemDefinition.h"
#include "Player/Health/HealthComponent.h"

UUtilityItemDefinition::UUtilityItemDefinition()
{
	Type = EItemType::Utility;
}

bool UUtilityItemDefinition::IsWastedHeal(const UItemDefinition& Item, const UHealthComponent* Health)
{
	const UUtilityItemDefinition* Utility = Cast<UUtilityItemDefinition>(&Item);
	return Utility && Utility->Effect == EUtilityEffect::Heal && (!Health || Health->GetHealth() >= Health->GetMaxHealth());
}
