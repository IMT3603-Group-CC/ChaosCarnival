#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MusicSettingsLibrary.generated.h"

/**
 * @brief The player's music volume, for the settings menu. Saved to this machine's GameUserSettings.ini,
 * so it is kept between runs and is not shared with other players.
 * Changes are heard straight away and saved at once: they need no Apply.
 */
UCLASS()
class CHAOSCARNIVAL_API UMusicSettingsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** @brief Gets the saved music volume, from 0 (silent) to 1 (full). 1 until the player changes it. */
	UFUNCTION(BlueprintPure, Category="Audio|Music")
	static float GetMusicVolume();

	/**
	 * @brief Sets, saves and applies the music volume.
	 * @param Volume From 0 (silent) to 1 (full). Values outside are clamped.
	 */
	UFUNCTION(BlueprintCallable, Category="Audio|Music", meta=(WorldContext="WorldContextObject"))
	static void SetMusicVolume(const UObject* WorldContextObject, float Volume);

	/**
	 * @brief Raises or lowers the music volume by Step, for the Music+ and Music- buttons.
	 * The result is rounded to whole percent, so repeated steps never drift.
	 * @param Step For example 0.1 for Music+ and -0.1 for Music-.
	 * @return The new volume, from 0 to 1.
	 */
	UFUNCTION(BlueprintCallable, Category="Audio|Music", meta=(WorldContext="WorldContextObject"))
	static float ChangeMusicVolume(const UObject* WorldContextObject, float Step = 0.1f);

	/** @brief The music volume as text for the menu, e.g. "70%". */
	UFUNCTION(BlueprintPure, Category="Audio|Music")
	static FText GetMusicVolumeText();
};
