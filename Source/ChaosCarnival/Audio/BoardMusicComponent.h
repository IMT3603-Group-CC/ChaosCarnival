#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TurnSystem/TurnManager.h"
#include "BoardMusicComponent.generated.h"

class UAudioComponent;
class USoundBase;

/**
 * @brief Plays the board music (Project Settings > Game > Chaos Carnival > Audio) on this machine.
 * Lives on the GameState and follows its replicated turn phase, so the host and every client hear it:
 * it plays while players are on the board and fades out while a minigame is played.
 */
UCLASS(ClassGroup=(Audio))
class CHAOSCARNIVAL_API UBoardMusicComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoardMusicComponent();

	/** @brief Sets the playing music to the saved music volume. Called when the player changes it. */
	void ApplyMusicVolume();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** @brief Bound to the GameState's OnTurnStateChanged. */
	UFUNCTION()
	void HandleTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber);

	/** @brief Starts or stops the music to match the phase. Does nothing if it already matches. */
	void UpdateMusic(ETurnPhase Phase);

	/** @brief True for every phase spent on the board. */
	static bool ShouldPlayIn(ETurnPhase Phase);

	/** @brief Creates MusicComponent the first time it is needed. Returns false if no music is set. */
	bool EnsureMusicComponent();

	/** @brief The playing music. Kept between minigames and restarted with FadeIn. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	/** @brief True once a missing BoardMusic setting has been reported, so it is only logged once. */
	bool bWarnedNoMusic = false;
};
