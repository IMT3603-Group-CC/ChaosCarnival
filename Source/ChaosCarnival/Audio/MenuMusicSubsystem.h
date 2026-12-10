#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MenuMusicSubsystem.generated.h"

class UAudioComponent;
class UWorld;
struct FActorsInitializedParams;

/**
 * @brief Plays the main menu music (Project Settings > Game > Chaos Carnival > Audio) in the main menu and the lobby
 * (Main Menu Map and Lobby Map, under Multiplayer). Lives on the game instance so the music carries on, without
 * restarting, when the player goes from the menu to the lobby or back. It fades out when any other level opens.
 * Follows the player's music volume like the board music.
 */
UCLASS()
class CHAOSCARNIVAL_API UMenuMusicSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** @brief Sets the playing music to the saved music volume. Called when the player changes it. */
	void ApplyMusicVolume();

	/** @brief True if World's level is the Main Menu Map or the Lobby Map setting, in a game or in Play In Editor. */
	static bool IsMenuMusicWorld(const UWorld& World);

private:
	/** @brief Bound to FWorldDelegates::OnWorldInitializedActors: starts, keeps or stops the music for the new level. */
	void HandleWorldInitializedActors(const FActorsInitializedParams& Params);

	/** @brief Fades the music in, if it is not already playing. */
	void Play(UWorld& World);

	/** @brief Fades the music out, if it is playing. */
	void Stop();

	/** @brief The music. Not tied to a level, so it keeps playing while the next one loads. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	FDelegateHandle WorldInitializedActorsHandle;
};
