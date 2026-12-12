#include "ChaosCarnivalSettings.h"

#include "Multiplayer/UI/LanGameRowWidget.h"
#include "Multiplayer/UI/LanMenuWidget.h"
#include "Multiplayer/UI/LobbyWidget.h"
#include "Animation/AnimSequence.h"
#include "Blueprint/UserWidget.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"

namespace
{
	/**
	 * @brief Makes a character from the carnival character pack. Every character has the same asset layout:
	 * /Game/ChaosCarnavial/Characters/<Folder>/SK_CC_<Folder> with Anim_<Folder>_Idle, _Walk, _Run and _Push.
	 * Its HUD portrait is /Game/UI/HUD/Texture/Portraits/T_Portrait_<PortraitName>.
	 * A secret character is only picked in the lobby, after the secret code.
	 */
	FPlayerCharacterOption MakeCarnivalCharacter(const FText& DisplayName, const FString& Folder, const FString& PortraitName,
		bool bSecret = false)
	{
		const FString Path = FString::Printf(TEXT("/Game/ChaosCarnavial/Characters/%s/"), *Folder);
		auto Asset = [&Path](const FString& Name)
		{
			return FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), *Path, *Name, *Name));
		};

		FPlayerCharacterOption Character;
		Character.DisplayName = DisplayName;
		Character.Mesh = TSoftObjectPtr<USkeletalMesh>(Asset(TEXT("SK_CC_") + Folder));
		Character.IdleAnimation = TSoftObjectPtr<UAnimSequence>(Asset(FString::Printf(TEXT("Anim_%s_Idle"), *Folder)));
		Character.MovingAnimation = TSoftObjectPtr<UAnimSequence>(Asset(FString::Printf(TEXT("Anim_%s_Walk"), *Folder)));
		Character.RunAnimation = TSoftObjectPtr<UAnimSequence>(Asset(FString::Printf(TEXT("Anim_%s_Run"), *Folder)));
		Character.PushAnimation = TSoftObjectPtr<UAnimSequence>(Asset(FString::Printf(TEXT("Anim_%s_Push"), *Folder)));
		const FString Portrait = TEXT("T_Portrait_") + PortraitName;
		Character.Portrait = TSoftObjectPtr<UTexture2D>(
			FSoftObjectPath(FString::Printf(TEXT("/Game/UI/HUD/Texture/Portraits/%s.%s"), *Portrait, *Portrait)));
		Character.bSecret = bSecret;
		return Character;
	}
}

UChaosCarnivalSettings::UChaosCarnivalSettings()
{
	CategoryName = TEXT("Game");
	SectionName = TEXT("Chaos Carnival");

	PlayerCharacters = {
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Jinx", "Jinx"), TEXT("JinxJester"), TEXT("Jinx")),
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Baron", "Baron"), TEXT("BaronRingmaster"), TEXT("Baron")),
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Vesper", "Vesper"), TEXT("VesperFortune"), TEXT("Vesper")),
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Patches", "Patches"), TEXT("PatchesRabbit"), TEXT("Patches")),
		// Easter eggs: the team, wrapped in their own photos.
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Simen", "Simen"), TEXT("Simen"), TEXT("Simen"), true),
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Bjorn", "Bjørn"), TEXT("Bjorn"), TEXT("Bjorn"), true),
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Frikk", "Frikk"), TEXT("Frikk"), TEXT("Frikk"), true),
		MakeCarnivalCharacter(NSLOCTEXT("PlayerCharacters", "Arpit", "Arpit"), TEXT("Arpit"), TEXT("Arpit"), true),
	};

	EndShowLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Results/L_CannonShow.L_CannonShow")));

	// Multiplayer defaults, so LAN play works without any config. Change them in the project settings.
	MainMenuMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/UI/MainMenu/MainMenuMap.MainMenuMap")));
	LobbyMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/L_Lobby.L_Lobby")));
	BoardMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/FAB/Maps/RPGTinyFantasyForest/MP_Island.MP_Island")));
	MainMenuWidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/UI/MainMenu/MainMenu.MainMenu_C")));
	LanMenuWidgetClass = TSoftClassPtr<ULanMenuWidget>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/WBP_LanMenu.WBP_LanMenu_C")));
	LanGameRowWidgetClass = TSoftClassPtr<ULanGameRowWidget>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/WBP_LanGameRow.WBP_LanGameRow_C")));
	LobbyWidgetClass = TSoftClassPtr<ULobbyWidget>(FSoftObjectPath(TEXT("/Game/UI/Multiplayer/WBP_Lobby.WBP_Lobby_C")));
}

const FPlayerCharacterOption* UChaosCarnivalSettings::GetPlayerCharacter(int32 CharacterIndex)
{
	const TArray<FPlayerCharacterOption>& Characters = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters;
	return Characters.IsValidIndex(CharacterIndex) ? &Characters[CharacterIndex] : nullptr;
}

TArray<int32> UChaosCarnivalSettings::GetOpenCharacters()
{
	const TArray<FPlayerCharacterOption>& Characters = GetDefault<UChaosCarnivalSettings>()->PlayerCharacters;
	TArray<int32> Open;
	for (int32 Index = 0; Index < Characters.Num(); ++Index)
	{
		if (!Characters[Index].bSecret)
		{
			Open.Add(Index);
		}
	}
	return Open;
}
