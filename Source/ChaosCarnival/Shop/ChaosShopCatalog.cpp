#include "Shop/ChaosShopCatalog.h"

#define LOCTEXT_NAMESPACE "ChaosShopCatalog"

namespace
{
	/** The item's icon in /Game/Items/Icons, e.g. "ConfettiCannon" -> T_Item_ConfettiCannon. */
	TSoftObjectPtr<UTexture2D> ItemIcon(const TCHAR* Name)
	{
		return TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(TEXT("/Game/Items/Icons/T_Item_%s.T_Item_%s"), Name, Name)));
	}
}

UConfettiCannonItem::UConfettiCannonItem()
{
	Name = LOCTEXT("ConfettiCannonName", "Confetti Cannon");
	Description = LOCTEXT("ConfettiCannonDescription", "Blast a rival with weaponized confetti for 25 damage.");
	Icon = ItemIcon(TEXT("ConfettiCannon"));
	Price = 8;
	Effect = EWeaponEffect::Damage;
	Magnitude = 25;
}

USpringLoadedBoxItem::USpringLoadedBoxItem()
{
	Name = LOCTEXT("SpringLoadedBoxName", "Spring-Loaded Surprise");
	Description = LOCTEXT("SpringLoadedBoxDescription", "An angry jack-in-the-box knocks a rival back 5 spaces.");
	Icon = ItemIcon(TEXT("SpringLoadedSurprise"));
	Price = 10;
	Effect = EWeaponEffect::PushBack;
	Magnitude = 5;
}

UTicketTornadoItem::UTicketTornadoItem()
{
	Name = LOCTEXT("TicketTornadoName", "Ticket Tornado");
	Description = LOCTEXT("TicketTornadoDescription", "Whisk 15 tickets out of a rival's pockets.");
	Icon = ItemIcon(TEXT("TicketTornado"));
	Price = 12;
	Effect = EWeaponEffect::StealTickets;
	Magnitude = 15;
}

UPopcornMineItem::UPopcornMineItem()
{
	Name = LOCTEXT("PopcornMineName", "Popcorn Mine");
	Description = LOCTEXT("PopcornMineDescription", "Plant an explosive snack that deals 25 damage when triggered.");
	Icon = ItemIcon(TEXT("PopcornMine"));
	Price = 7;
	Effect = ETrapEffect::Damage;
	Magnitude = 25;
}

UGlueGeyserItem::UGlueGeyserItem()
{
	Name = LOCTEXT("GlueGeyserName", "Glue Geyser");
	Description = LOCTEXT("GlueGeyserDescription", "Leave a sticky surprise that makes its victim skip 2 turns.");
	Icon = ItemIcon(TEXT("GlueGeyser"));
	Price = 14;
	Effect = ETrapEffect::SkipTurn;
	Magnitude = 2;
}

URocketSkatesItem::URocketSkatesItem()
{
	Name = LOCTEXT("RocketSkatesName", "Runaway Rocket Skates");
	Description = LOCTEXT("RocketSkatesDescription", "Strap in and add 5 extra steps to your movement this turn.");
	Icon = ItemIcon(TEXT("RunawayRocketSkates"));
	Price = 9;
	Effect = EUtilityEffect::ExtraSteps;
	Magnitude = 5;
}

UBubbleOfTroubleItem::UBubbleOfTroubleItem()
{
	Name = LOCTEXT("BubbleOfTroubleName", "Bubble of Trouble");
	Description = LOCTEXT("BubbleOfTroubleDescription", "A ridiculous bubble blocks the next weapon or trap hit.");
	Icon = ItemIcon(TEXT("BubbleOfTrouble"));
	Price = 8;
	Effect = EUtilityEffect::Shield;
	Magnitude = 1;
}

URiggedReelItem::URiggedReelItem()
{
	Name = LOCTEXT("RiggedReelName", "Rigged Reel");
	Description = LOCTEXT("RiggedReelDescription", "Take 2 extra movement spins and keep the result you want.");
	Icon = ItemIcon(TEXT("RiggedReel"));
	Price = 11;
	Effect = EUtilityEffect::Reroll;
	Magnitude = 2;
}

TArray<UItemDefinition*> UChaosShopCatalog::GetChaosItems()
{
	return {
		GetMutableDefault<UConfettiCannonItem>(),
		GetMutableDefault<USpringLoadedBoxItem>(),
		GetMutableDefault<UTicketTornadoItem>(),
		GetMutableDefault<UPopcornMineItem>(),
		GetMutableDefault<UGlueGeyserItem>(),
		GetMutableDefault<URocketSkatesItem>(),
		GetMutableDefault<UBubbleOfTroubleItem>(),
		GetMutableDefault<URiggedReelItem>()
	};
}

#undef LOCTEXT_NAMESPACE
