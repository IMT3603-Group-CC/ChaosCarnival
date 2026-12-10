#include "Audio/BoardMusicComponent.h"

#include "Audio/GameSounds.h"
#include "Audio/MusicSettingsLibrary.h"
#include "Components/AudioComponent.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogBoardMusic, Log, All);

UBoardMusicComponent::UBoardMusicComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
}

void UBoardMusicComponent::BeginPlay()
{
	Super::BeginPlay();

	// A dedicated server has no one listening.
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	AChaosCarnivalGameState* GameState = Cast<AChaosCarnivalGameState>(GetOwner());
	if (!GameState)
	{
		UE_LOG(LogBoardMusic, Warning, TEXT("BoardMusicComponent must be on an AChaosCarnivalGameState."));
		return;
	}

	GameState->OnTurnStateChanged.AddDynamic(this, &UBoardMusicComponent::HandleTurnStateChanged);

	// A client joining mid-match may already have a phase that will not change again soon.
	UpdateMusic(GameState->GetTurnPhase());
}

void UBoardMusicComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (MusicComponent)
	{
		MusicComponent->Stop();
	}
	if (AmbienceComponent)
	{
		AmbienceComponent->Stop();
	}

	Super::EndPlay(EndPlayReason);
}

void UBoardMusicComponent::HandleTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	UpdateMusic(Phase);
}

bool UBoardMusicComponent::ShouldPlayIn(ETurnPhase Phase)
{
	return Phase != ETurnPhase::NotStarted && Phase != ETurnPhase::PlayingMinigame;
}

void UBoardMusicComponent::UpdateMusic(ETurnPhase Phase)
{
	const float FadeTime = GetDefault<UChaosCarnivalSettings>()->MusicFadeTime;
	UpdateAmbience(ShouldPlayIn(Phase), FadeTime);

	if (ShouldPlayIn(Phase))
	{
		if (MusicComponent && MusicComponent->IsPlaying())
		{
			return;
		}
		if (!EnsureMusicComponent())
		{
			return;
		}
		UE_LOG(LogBoardMusic, Log, TEXT("Board music: play (phase %s)."), *UEnum::GetValueAsString(Phase));
		MusicComponent->FadeIn(FadeTime);
	}
	else if (MusicComponent && MusicComponent->IsPlaying())
	{
		UE_LOG(LogBoardMusic, Log, TEXT("Board music: stop (phase %s)."), *UEnum::GetValueAsString(Phase));
		MusicComponent->FadeOut(FadeTime, 0.f);
	}
}

bool UBoardMusicComponent::EnsureMusicComponent()
{
	if (MusicComponent)
	{
		return true;
	}

	USoundBase* Music = GetDefault<UChaosCarnivalSettings>()->BoardMusic.LoadSynchronous();
	if (!Music)
	{
		if (!bWarnedNoMusic)
		{
			bWarnedNoMusic = true;
			UE_LOG(LogBoardMusic, Log, TEXT("No Board Music set in Project Settings > Chaos Carnival > Audio; playing without music."));
		}
		return false;
	}

	MusicComponent = UGameplayStatics::CreateSound2D(
		this, Music, 1.f, 1.f, 0.f, nullptr,
		/*bPersistAcrossLevelTransition*/ false,
		/*bAutoDestroy*/ false);
	ApplyMusicVolume();
	return MusicComponent != nullptr;
}

void UBoardMusicComponent::UpdateAmbience(bool bPlay, float FadeTime)
{
	if (!bPlay)
	{
		if (AmbienceComponent && AmbienceComponent->IsPlaying())
		{
			AmbienceComponent->FadeOut(FadeTime, 0.f);
		}
		return;
	}

	if (!AmbienceComponent)
	{
		const FGameSound& Ambience = UGameSounds::Get().BoardAmbience;
		USoundBase* Sound = UGameSounds::PickTake(Ambience);
		if (!Sound)
		{
			return;
		}
		AmbienceComponent = UGameplayStatics::CreateSound2D(
			this, Sound, 1.f, 1.f, 0.f, nullptr,
			/*bPersistAcrossLevelTransition*/ false,
			/*bAutoDestroy*/ false);
		AmbienceVolume = Ambience.Volume;
		ApplyMusicVolume();
	}
	if (AmbienceComponent && !AmbienceComponent->IsPlaying())
	{
		AmbienceComponent->FadeIn(FadeTime);
	}
}

void UBoardMusicComponent::ApplyMusicVolume()
{
	const float MusicVolume = UMusicSettingsLibrary::GetMusicVolume();
	if (MusicComponent)
	{
		MusicComponent->SetVolumeMultiplier(MusicVolume);
	}
	if (AmbienceComponent)
	{
		AmbienceComponent->SetVolumeMultiplier(AmbienceVolume * MusicVolume);
	}
}
