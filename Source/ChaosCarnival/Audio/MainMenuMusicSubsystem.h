#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MainMenuMusicSubsystem.generated.h"

class UAudioComponent;

/**
 * @brief Plays the main menu music (Project Settings > Game > Chaos Carnival > Audio) while the main menu map is open.
 * There is one per game world; it only plays in the world whose level is Main Menu Map. The music stops with the world,
 * so opening the lobby or a match stops it. Follows the player's music volume like the board music.
 */
UCLASS()
class CHAOSCARNIVAL_API UMainMenuMusicSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** @brief Sets the playing music to the saved music volume. Called when the player changes it. */
	void ApplyMusicVolume();

	/** @brief True if World's level is the Main Menu Map setting, in a game or in Play In Editor. */
	static bool IsMainMenuWorld(const UWorld& World);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	/** @brief The playing music, or null outside the main menu or with no music set. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;
};
