#include "Audio/MenuMusicSubsystem.h"

#include "Audio/MusicSettingsLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogMenuMusic, Log, All);

void UMenuMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Fires for every level that starts, however it was opened: at launch, in Play In Editor, by OpenLevel,
	// by joining a host and by seamless travel.
	WorldInitializedActorsHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(
		this, &UMenuMusicSubsystem::HandleWorldInitializedActors);
}

void UMenuMusicSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(WorldInitializedActorsHandle);
	if (MusicComponent)
	{
		MusicComponent->Stop();
		MusicComponent = nullptr;
	}

	Super::Deinitialize();
}

bool UMenuMusicSubsystem::IsMenuMusicWorld(const UWorld& World)
{
	const UChaosCarnivalSettings* Settings = GetDefault<UChaosCarnivalSettings>();
	const FString Package = UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	for (const TSoftObjectPtr<UWorld>& MenuMap : {Settings->MainMenuMap, Settings->LobbyMap})
	{
		const FString MenuPackage = MenuMap.GetLongPackageName();
		if (!MenuPackage.IsEmpty() && Package == MenuPackage)
		{
			return true;
		}
	}
	return false;
}

void UMenuMusicSubsystem::HandleWorldInitializedActors(const FActorsInitializedParams& Params)
{
	UWorld* World = Params.World;
	// Other game instances (other Play In Editor players) and editor preview worlds look after themselves.
	if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	// A dedicated server has no one listening.
	if (World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (IsMenuMusicWorld(*World))
	{
		Play(*World);
	}
	else
	{
		Stop();
	}
}

void UMenuMusicSubsystem::Play(UWorld& World)
{
	if (MusicComponent && MusicComponent->IsPlaying())
	{
		return;
	}

	const UChaosCarnivalSettings* Settings = GetDefault<UChaosCarnivalSettings>();
	if (!MusicComponent)
	{
		USoundBase* Music = Settings->MainMenuMusic.LoadSynchronous();
		if (!Music)
		{
			UE_LOG(LogMenuMusic, Log, TEXT("No Main Menu Music set in Project Settings > Chaos Carnival > Audio; menus play without music."));
			return;
		}

		MusicComponent = UGameplayStatics::CreateSound2D(
			&World, Music, 1.f, 1.f, 0.f, nullptr,
			/*bPersistAcrossLevelTransition*/ true,
			/*bAutoDestroy*/ false);
		if (!MusicComponent)
		{
			// No audio device, e.g. a -nosound run.
			return;
		}
	}

	ApplyMusicVolume();
	UE_LOG(LogMenuMusic, Log, TEXT("Menu music: play (%s)."), *UWorld::RemovePIEPrefix(World.GetOutermost()->GetName()));
	MusicComponent->FadeIn(Settings->MusicFadeTime);
}

void UMenuMusicSubsystem::Stop()
{
	if (MusicComponent && MusicComponent->IsPlaying())
	{
		UE_LOG(LogMenuMusic, Log, TEXT("Menu music: stop."));
		MusicComponent->FadeOut(GetDefault<UChaosCarnivalSettings>()->MusicFadeTime, 0.f);
	}
}

void UMenuMusicSubsystem::ApplyMusicVolume()
{
	if (MusicComponent)
	{
		MusicComponent->SetVolumeMultiplier(UMusicSettingsLibrary::GetMusicVolume());
	}
}
