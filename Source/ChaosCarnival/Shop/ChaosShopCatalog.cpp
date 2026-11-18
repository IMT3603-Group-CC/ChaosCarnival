#include "Shop/ChaosShopCatalog.h"

#define LOCTEXT_NAMESPACE "ChaosShopCatalog"

UConfettiCannonItem::UConfettiCannonItem()
{
	Name = LOCTEXT("ConfettiCannonName", "Confetti Cannon");
	Description = LOCTEXT("ConfettiCannonDescription", "Blast a rival with weaponized confetti for 2 damage.");
	Price = 8;
	Effect = EWeaponEffect::Damage;
	Magnitude = 2;
}

USpringLoadedBoxItem::USpringLoadedBoxItem()
{
	Name = LOCTEXT("SpringLoadedBoxName", "Spring-Loaded Surprise");
	Description = LOCTEXT("SpringLoadedBoxDescription", "An angry jack-in-the-box knocks a rival back 3 spaces.");
	Price = 10;
	Effect = EWeaponEffect::PushBack;
	Magnitude = 3;
}

UTicketTornadoItem::UTicketTornadoItem()
{
	Name = LOCTEXT("TicketTornadoName", "Ticket Tornado");
	Description = LOCTEXT("TicketTornadoDescription", "Whisk 6 tickets out of a rival's pockets.");
	Price = 12;
	Effect = EWeaponEffect::StealTickets;
	Magnitude = 6;
}

UPopcornMineItem::UPopcornMineItem()
{
	Name = LOCTEXT("PopcornMineName", "Popcorn Mine");
	Description = LOCTEXT("PopcornMineDescription", "Plant an explosive snack that deals 2 damage when triggered.");
	Price = 7;
	Effect = ETrapEffect::Damage;
	Magnitude = 2;
}

UGlueGeyserItem::UGlueGeyserItem()
{
	Name = LOCTEXT("GlueGeyserName", "Glue Geyser");
	Description = LOCTEXT("GlueGeyserDescription", "Leave a sticky surprise that makes its victim skip 1 turn.");
	Price = 14;
	Effect = ETrapEffect::SkipTurn;
	Magnitude = 1;
}

URocketSkatesItem::URocketSkatesItem()
{
	Name = LOCTEXT("RocketSkatesName", "Runaway Rocket Skates");
	Description = LOCTEXT("RocketSkatesDescription", "Strap in and add 3 extra steps to your movement this turn.");
	Price = 9;
	Effect = EUtilityEffect::ExtraSteps;
	Magnitude = 3;
}

UBubbleOfTroubleItem::UBubbleOfTroubleItem()
{
	Name = LOCTEXT("BubbleOfTroubleName", "Bubble of Trouble");
	Description = LOCTEXT("BubbleOfTroubleDescription", "A ridiculous bubble blocks the next weapon or trap hit.");
	Price = 8;
	Effect = EUtilityEffect::Shield;
	Magnitude = 1;
}

URiggedReelItem::URiggedReelItem()
{
	Name = LOCTEXT("RiggedReelName", "Rigged Reel");
	Description = LOCTEXT("RiggedReelDescription", "Take 1 extra movement spin and keep the result you want.");
	Price = 11;
	Effect = EUtilityEffect::Reroll;
	Magnitude = 1;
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
