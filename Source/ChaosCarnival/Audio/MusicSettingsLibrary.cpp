#include "Audio/MusicSettingsLibrary.h"

#include "Audio/BoardMusicComponent.h"
#include "Audio/MenuMusicSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* MusicConfigSection = TEXT("/Script/ChaosCarnival.MusicSettings");
	const TCHAR* MusicVolumeKey = TEXT("MusicVolume");
}

float UMusicSettingsLibrary::GetMusicVolume()
{
	float Volume = 1.f;
	if (GConfig)
	{
		GConfig->GetFloat(MusicConfigSection, MusicVolumeKey, Volume, GGameUserSettingsIni);
	}
	return FMath::Clamp(Volume, 0.f, 1.f);
}

void UMusicSettingsLibrary::SetMusicVolume(const UObject* WorldContextObject, float Volume)
{
	Volume = FMath::Clamp(Volume, 0.f, 1.f);

	if (GConfig)
	{
		GConfig->SetFloat(MusicConfigSection, MusicVolumeKey, Volume, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// Apply to the music playing now, on the board or in the main menu. Music started later reads the saved value.
	UWorld* World = GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (UBoardMusicComponent* BoardMusic = GameState ? GameState->FindComponentByClass<UBoardMusicComponent>() : nullptr)
	{
		BoardMusic->ApplyMusicVolume();
	}
	if (UMenuMusicSubsystem* MenuMusic = UGameInstance::GetSubsystem<UMenuMusicSubsystem>(World ? World->GetGameInstance() : nullptr))
	{
		MenuMusic->ApplyMusicVolume();
	}
}

float UMusicSettingsLibrary::ChangeMusicVolume(const UObject* WorldContextObject, float Step)
{
	const float NewVolume = FMath::RoundToFloat((GetMusicVolume() + Step) * 100.f) / 100.f;
	SetMusicVolume(WorldContextObject, NewVolume);
	return GetMusicVolume();
}

FText UMusicSettingsLibrary::GetMusicVolumeText()
{
	return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(GetMusicVolume() * 100.f)));
}
