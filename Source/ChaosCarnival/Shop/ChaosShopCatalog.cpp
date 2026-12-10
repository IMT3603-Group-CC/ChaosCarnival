#include "Shop/ChaosShopCatalog.h"
#include "Items/TrapMarker.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Sound/SoundBase.h"

#define LOCTEXT_NAMESPACE "ChaosShopCatalog"

namespace
{
	/** The item's icon in /Game/Items/Icons, e.g. "ConfettiCannon" -> T_Item_ConfettiCannon. */
	TSoftObjectPtr<UTexture2D> ItemIcon(const TCHAR* Name)
	{
		return TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(TEXT("/Game/Items/Icons/T_Item_%s.T_Item_%s"), Name, Name)));
	}

	/** An asset in /Game/Items/Carnival, e.g. "Meshes/SM_Item_Ticket". */
	template <typename T>
	TSoftObjectPtr<T> CarnivalAsset(const FString& Path)
	{
		FString Name = Path;
		Path.Split(TEXT("/"), nullptr, &Name, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		return TSoftObjectPtr<T>(FSoftObjectPath(FString::Printf(TEXT("/Game/Items/Carnival/%s.%s"), *Path, *Name)));
	}

	/**
	 * The item's use action from /Game/Items/Carnival: the character's A_CC_Use_X with SK_Item_X_Use.
	 * The seconds come from the item pack's action timelines (assets/carnival_items/action_timelines.json).
	 */
	FItemAction MakeUseAction(const TCHAR* Name, float EffectSeconds, float Seconds)
	{
		const FString Item = FString::Printf(TEXT("AnimatedItems/SK_Item_%s_Use/SK_Item_%s_Use"), Name, Name);
		FItemAction Action;
		Action.CharacterAnimation = CarnivalAsset<UAnimSequence>(FString::Printf(TEXT("CharacterActions/A_CC_Use_%s"), Name));
		Action.ItemModel = CarnivalAsset<USkeletalMesh>(Item);
		Action.ItemAnimation = CarnivalAsset<UAnimSequence>(Item + TEXT("_Anim"));
		Action.EffectSeconds = EffectSeconds;
		Action.Seconds = Seconds;
		return Action;
	}

	/** A trap waits on the board as SK_Item_X_Trigger, where the use action puts it down, and goes off with its animation. */
	void SetTrapModel(UTrapItemDefinition& Trap, const TCHAR* Name)
	{
		const FString Model = FString::Printf(TEXT("AnimatedItems/SK_Item_%s_Trigger/SK_Item_%s_Trigger"), Name, Name);
		Trap.TrapActor = ATrapMarker::StaticClass();
		Trap.TriggerModel = CarnivalAsset<USkeletalMesh>(Model);
		Trap.TriggerAnimation = CarnivalAsset<UAnimSequence>(Model + TEXT("_Anim"));
		// The use actions put traps down 37 cm in front of the character.
		Trap.DropOffset = FVector(0.f, 37.f, 0.f);
	}

	TSoftObjectPtr<UStaticMesh> EffectMesh(const TCHAR* Name)
	{
		return CarnivalAsset<UStaticMesh>(FString::Printf(TEXT("Meshes/SM_Item_%s"), Name));
	}

	/** A recorded sound in /Game/Audio, e.g. "Items/S_Item_ConfettiCannon_Pop". */
	TSoftObjectPtr<USoundBase> Recording(const FString& Path)
	{
		FString Name = Path;
		Path.Split(TEXT("/"), nullptr, &Name, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/Audio/%s.%s"), *Path, *Name)));
	}

	/**
	 * A sound of the use action, Seconds into it. The times match the events in the item pack's action
	 * timelines (assets/carnival_items/action_timelines.json), e.g. a cannon's "Fire".
	 */
	FItemActionSound SoundAt(const TCHAR* Path, float Seconds)
	{
		FItemActionSound Sound;
		Sound.Sound = Recording(Path);
		Sound.Seconds = Seconds;
		return Sound;
	}
}

UConfettiCannonItem::UConfettiCannonItem()
{
	Name = LOCTEXT("ConfettiCannonName", "Confetti Cannon");
	Description = LOCTEXT("ConfettiCannonDescription", "Blast a rival with weaponized confetti for 25 damage.");
	Icon = ItemIcon(TEXT("ConfettiCannon"));
	UseAction = MakeUseAction(TEXT("ConfettiCannon"), 1.25f, 2.8f);
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_ConfettiCannon_Pop"), 1.25f)};
	HitPieces = {EffectMesh(TEXT("Confetti_Red")), EffectMesh(TEXT("Confetti_Ivory")), EffectMesh(TEXT("Confetti_Teal")),
		EffectMesh(TEXT("Confetti_Gold"))};
	Price = 8;
	Effect = EWeaponEffect::Damage;
	Magnitude = 25;
}

USpringLoadedBoxItem::USpringLoadedBoxItem()
{
	Name = LOCTEXT("SpringLoadedBoxName", "Spring-Loaded Surprise");
	Description = LOCTEXT("SpringLoadedBoxDescription", "An angry jack-in-the-box knocks a rival back 5 spaces.");
	Icon = ItemIcon(TEXT("SpringLoadedSurprise"));
	UseAction = MakeUseAction(TEXT("SpringLoadedSurprise"), 1.2f, 2.8f);
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_SpringSurprise_Boing"), 1.2f)};
	Price = 10;
	Effect = EWeaponEffect::PushBack;
	Magnitude = 5;
}

UTicketTornadoItem::UTicketTornadoItem()
{
	Name = LOCTEXT("TicketTornadoName", "Ticket Tornado");
	Description = LOCTEXT("TicketTornadoDescription", "Whisk 15 tickets out of a rival's pockets.");
	Icon = ItemIcon(TEXT("TicketTornado"));
	UseAction = MakeUseAction(TEXT("TicketTornado"), 2.1f, 3.2f);
	// From when the tornado starts sucking until the tickets are gone.
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_TicketTornado_Whoosh"), 1.05f)};
	HitPieces = {EffectMesh(TEXT("Ticket"))};
	Price = 12;
	Effect = EWeaponEffect::StealTickets;
	Magnitude = 15;
}

UPopcornMineItem::UPopcornMineItem()
{
	Name = LOCTEXT("PopcornMineName", "Popcorn Mine");
	Description = LOCTEXT("PopcornMineDescription", "Plant an explosive snack that deals 25 damage when triggered.");
	Icon = ItemIcon(TEXT("PopcornMine"));
	// Put down at the end of the action, when the trap left on the board takes over from the one in the hands.
	UseAction = MakeUseAction(TEXT("PopcornMine"), 3.0f, 3.0f);
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_PopcornMine_Place"), 1.35f)};
	SetTrapModel(*this, TEXT("PopcornMine"));
	HitSound = Recording(TEXT("Items/S_Item_PopcornMine_Burst"));
	Price = 7;
	Effect = ETrapEffect::Damage;
	Magnitude = 25;
}

UGlueGeyserItem::UGlueGeyserItem()
{
	Name = LOCTEXT("GlueGeyserName", "Glue Geyser");
	Description = LOCTEXT("GlueGeyserDescription", "Leave a sticky surprise that makes its victim skip 2 turns.");
	Icon = ItemIcon(TEXT("GlueGeyser"));
	// Put down at the end of the action, when the trap left on the board takes over from the one in the hands.
	UseAction = MakeUseAction(TEXT("GlueGeyser"), 3.0f, 3.0f);
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_PopcornMine_Place"), 1.35f)};
	SetTrapModel(*this, TEXT("GlueGeyser"));
	HitSound = Recording(TEXT("Items/S_Item_GlueGeyser_Splurt"));
	Price = 14;
	Effect = ETrapEffect::SkipTurn;
	Magnitude = 2;
}

URocketSkatesItem::URocketSkatesItem()
{
	Name = LOCTEXT("RocketSkatesName", "Runaway Rocket Skates");
	Description = LOCTEXT("RocketSkatesDescription", "Strap in and add 5 extra steps to your movement this turn.");
	Icon = ItemIcon(TEXT("RunawayRocketSkates"));
	UseAction = MakeUseAction(TEXT("RunawayRocketSkates"), 1.1f, 3.6f);
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_RocketSkates_Ignite"), 1.1f)};
	Price = 9;
	Effect = EUtilityEffect::ExtraSteps;
	Magnitude = 5;
}

UBubbleOfTroubleItem::UBubbleOfTroubleItem()
{
	Name = LOCTEXT("BubbleOfTroubleName", "Bubble of Trouble");
	Description = LOCTEXT("BubbleOfTroubleDescription", "A ridiculous bubble blocks the next weapon or trap hit.");
	Icon = ItemIcon(TEXT("BubbleOfTrouble"));
	UseAction = MakeUseAction(TEXT("BubbleOfTrouble"), 1.35f, 3.2f);
	// Blown up until it closes around the player.
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_Bubble_Blow"), 0.5f)};
	// The bubble bursts into glints when it pops.
	HitPieces = {EffectMesh(TEXT("BubbleGlint"))};
	Price = 8;
	Effect = EUtilityEffect::Shield;
	Magnitude = 1;
}

URiggedReelItem::URiggedReelItem()
{
	Name = LOCTEXT("RiggedReelName", "Rigged Reel");
	Description = LOCTEXT("RiggedReelDescription", "Take 2 extra movement spins and keep the result you want.");
	Icon = ItemIcon(TEXT("RiggedReel"));
	UseAction = MakeUseAction(TEXT("RiggedReel"), 2.55f, 3.6f);
	UseAction.Sounds = {SoundAt(TEXT("Board/S_Slot_Lever"), 1.2f), SoundAt(TEXT("Items/S_Item_RiggedReel_Rig"), 1.25f),
		SoundAt(TEXT("Board/S_Slot_ReelStop_01"), 2.5f)};
	Price = 11;
	Effect = EUtilityEffect::Reroll;
	Magnitude = 2;
}

UChaosJuiceItem::UChaosJuiceItem()
{
	Name = LOCTEXT("ChaosJuiceName", "Chaos Juice");
	Description = LOCTEXT("ChaosJuiceDescription", "Gulp down a fizzy carnival potion and get 25 health back.");
	Icon = ItemIcon(TEXT("ChaosJuice"));
	// The health comes back as the hearts float up, after the drink.
	UseAction = MakeUseAction(TEXT("ChaosJuice"), 1.85f, 3.6f);
	// Uncorked, drunk, and a happy sigh before the cork goes back in.
	UseAction.Sounds = {SoundAt(TEXT("Items/S_Item_ChaosJuice_Cork"), 0.85f), SoundAt(TEXT("Items/S_Item_ChaosJuice_Gulp"), 1.3f),
		SoundAt(TEXT("Items/S_Item_ChaosJuice_Ahh"), 2.5f)};
	Price = 8;
	Effect = EUtilityEffect::Heal;
	Magnitude = 25;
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
		GetMutableDefault<URiggedReelItem>(),
		GetMutableDefault<UChaosJuiceItem>()
	};
}

#undef LOCTEXT_NAMESPACE
