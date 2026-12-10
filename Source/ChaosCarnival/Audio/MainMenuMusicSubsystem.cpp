#include "Audio/MainMenuMusicSubsystem.h"

#include "Audio/MusicSettingsLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogMainMenuMusic, Log, All);

bool UMainMenuMusicSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UMainMenuMusicSubsystem::IsMainMenuWorld(const UWorld& World)
{
	const FString MenuPackage = GetDefault<UChaosCarnivalSettings>()->MainMenuMap.GetLongPackageName();
	return !MenuPackage.IsEmpty() && UWorld::RemovePIEPrefix(World.GetOutermost()->GetName()) == MenuPackage;
}

void UMainMenuMusicSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// A dedicated server has no one listening.
	if (InWorld.GetNetMode() == NM_DedicatedServer || !IsMainMenuWorld(InWorld))
	{
		return;
	}

	const UChaosCarnivalSettings* Settings = GetDefault<UChaosCarnivalSettings>();
	USoundBase* Music = Settings->MainMenuMusic.LoadSynchronous();
	if (!Music)
	{
		UE_LOG(LogMainMenuMusic, Log, TEXT("No Main Menu Music set in Project Settings > Chaos Carnival > Audio; menu plays without music."));
		return;
	}

	MusicComponent = UGameplayStatics::CreateSound2D(
		&InWorld, Music, 1.f, 1.f, 0.f, nullptr,
		/*bPersistAcrossLevelTransition*/ false,
		/*bAutoDestroy*/ false);
	if (!MusicComponent)
	{
		// No audio device, e.g. a -nosound run.
		return;
	}

	ApplyMusicVolume();
	UE_LOG(LogMainMenuMusic, Log, TEXT("Main menu music: play %s."), *Music->GetName());
	MusicComponent->FadeIn(Settings->MusicFadeTime);
}

void UMainMenuMusicSubsystem::Deinitialize()
{
	if (MusicComponent)
	{
		MusicComponent->Stop();
		MusicComponent = nullptr;
	}

	Super::Deinitialize();
}

void UMainMenuMusicSubsystem::ApplyMusicVolume()
{
	if (MusicComponent)
	{
		MusicComponent->SetVolumeMultiplier(UMusicSettingsLibrary::GetMusicVolume());
	}
}
