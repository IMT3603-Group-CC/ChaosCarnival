#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameSounds.generated.h"

class AGameStateBase;
class IInputProcessor;
class UAudioComponent;
class USoundBase;
enum class ETurnPhase : uint8;

/**
 * @brief One sound effect: one or more recorded takes. Each time it plays, one take is picked at random,
 * so repeated sounds like the hurt voices don't all sound the same.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FGameSound
{
	GENERATED_BODY()

	/** @brief The takes. Leave empty for no sound. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TArray<TSoftObjectPtr<USoundBase>> Takes;

	/** @brief How loud it plays: 1 is as recorded. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0"))
	float Volume = 1.f;
};

/**
 * @brief The game's sound effects, editable in Project Settings > Game > Chaos Carnival Sounds.
 * Saved to DefaultGame.ini so the whole team shares them. The defaults are the recordings in /Game/Audio.
 * Item sounds are set on each item (UItemDefinition), the board music in Project Settings > Chaos Carnival.
 *
 * Every sound plays on each machine by itself, the same in both ears: the board camera is far away,
 * so placing sounds in the world would only make them quieter.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Chaos Carnival Sounds"))
class CHAOSCARNIVAL_API UGameSounds : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UGameSounds();

	/** @brief The sounds, as set in the project settings. */
	static const UGameSounds& Get();

	/** @brief Loads one of the sound's takes, picked at random. Null if it has none. */
	static USoundBase* PickTake(const FGameSound& Sound);

	/**
	 * @brief Plays one of the sound's takes on this machine.
	 * @param WorldContextObject Anything in the world the sound plays in.
	 * @param Sound The sound to play.
	 * @param Delay Seconds to wait first. The sound is skipped if the world ends before then.
	 * @return The playing sound, to stop a looping one. Null if it was delayed or nothing plays, like on a server
	 * without audio or in a test.
	 */
	static UAudioComponent* Play(const UObject* WorldContextObject, const FGameSound& Sound, float Delay = 0.f);

	/** @brief Plays one sound on this machine. Same as above, for a single sound like an item's. */
	static UAudioComponent* PlaySound(const UObject* WorldContextObject, USoundBase* Sound, float Volume = 1.f,
		float Delay = 0.f);

	/**
	 * @brief Starts the barker's countdown so that its "GO!" is heard when a minigame starts.
	 * Does nothing if there is not enough time left to hear the start of it.
	 * @param WorldContextObject Anything in the minigame's world.
	 * @param GoServerTime The server's world time when the minigame starts (AGameStateBase::GetServerWorldTimeSeconds).
	 */
	static void PlayCountdown(const UObject* WorldContextObject, double GoServerTime);

	// Board

	/** @brief The slot machine's lever, when the reels start. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound SlotLever;

	/** @brief Loops while the reels spin. The sound must be set to loop. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound SlotSpin;

	/** @brief Each reel as it stops. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound SlotReelStop;

	/** @brief A pawn's step from one tile to the next. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound BoardHop;

	/** @brief A pawn going through a portal. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound Portal;

	/** @brief A player landing on a tile that gives tickets. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound TicketsGain;

	/** @brief A player landing on a tile that takes tickets. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound TicketsLose;

	/** @brief The drumroll when a minigame starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound MinigameDrumroll;

	/** @brief Quiet carnival sounds looped under the board music. Follows the player's music volume. */
	UPROPERTY(Config, EditAnywhere, Category = "Board")
	FGameSound BoardAmbience;

	// Barker

	/** @brief When the first turn of the match starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound StepRightUp;

	/** @brief To the player whose turn starts, on their machine only. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound YourTurn;

	/** @brief With the drumroll when a minigame starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound MinigameTime;

	/** @brief Probability (0 to 1) that the "minigame time" voiceline plays when a minigame starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker", meta = (ClampMin = "0", ClampMax = "1"))
	float MinigameTimeChance = 0.35f;

	/** @brief "3, 2, 1, GO!" before a minigame starts. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound Countdown;

	/** @brief Seconds into the countdown recording when the barker says "GO!". The minigame starts then. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker", meta = (ClampMin = "0", Units = "s"))
	float CountdownGoSeconds = 1.94f;

	/** @brief When the shop opens. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound ShopWelcome;

	/** @brief After an item is bought. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound Sold;

	/** @brief Instead of the welcome, when the shop opens for a player who can't afford anything. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound NotEnoughTickets;

	/** @brief When the match ends. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound GameOver;

	/** @brief In the end show, after every player has been fired from the cannon. */
	UPROPERTY(Config, EditAnywhere, Category = "Barker")
	FGameSound Winner;

	// Voices: the same for every character.

	/** @brief A player losing health. */
	UPROPERTY(Config, EditAnywhere, Category = "Voices")
	FGameSound Hurt;

	/** @brief A player losing their last health. */
	UPROPERTY(Config, EditAnywhere, Category = "Voices")
	FGameSound Eliminated;

	/** @brief When a minigame's results are shown. */
	UPROPERTY(Config, EditAnywhere, Category = "Voices")
	FGameSound Win;

	/** @brief A player using a weapon on a rival. */
	UPROPERTY(Config, EditAnywhere, Category = "Voices")
	FGameSound Taunt;

	/** @brief A player shoving on the Shrinking Carousel. */
	UPROPERTY(Config, EditAnywhere, Category = "Voices")
	FGameSound Shove;

	/** @brief A player falling off the Shrinking Carousel. */
	UPROPERTY(Config, EditAnywhere, Category = "Voices")
	FGameSound Fall;

	// Items

	/** @brief A Bubble of Trouble popping when it blocks a hit. */
	UPROPERTY(Config, EditAnywhere, Category = "Items")
	FGameSound ShieldPop;

	// Shop

	/** @brief When the shop opens. */
	UPROPERTY(Config, EditAnywhere, Category = "Shop")
	FGameSound ShopBell;

	/** @brief An item bought. */
	UPROPERTY(Config, EditAnywhere, Category = "Shop")
	FGameSound ShopBuy;

	/** @brief A purchase the shop turned down. */
	UPROPERTY(Config, EditAnywhere, Category = "Shop")
	FGameSound ShopDenied;

	// Menus

	/** @brief Clicking any button in any menu. */
	UPROPERTY(Config, EditAnywhere, Category = "Menus")
	FGameSound ButtonClick;

	/** @brief Moving the mouse onto any button that can be clicked. */
	UPROPERTY(Config, EditAnywhere, Category = "Menus")
	FGameSound ButtonHover;

	// Lobby

	/** @brief A player joining the lobby. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby")
	FGameSound LobbyJoin;

	/** @brief A player changing character in the lobby. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby")
	FGameSound CharacterSwap;

	/** @brief The secret code typed in the lobby, on that player's machine only. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby")
	FGameSound SecretUnlock;

	// Crowd

	/** @brief A jackpot on the slot machine, and each player landing in the end show. */
	UPROPERTY(Config, EditAnywhere, Category = "Crowd")
	FGameSound Cheer;

	/** @brief A minigame's results, and the winner of the match. */
	UPROPERTY(Config, EditAnywhere, Category = "Crowd")
	FGameSound Applause;

	// End show

	/** @brief A player being fired from the cannon. */
	UPROPERTY(Config, EditAnywhere, Category = "End Show")
	FGameSound CannonShot;

	/** @brief A fired player landing. */
	UPROPERTY(Config, EditAnywhere, Category = "End Show")
	FGameSound CannonLanding;
};

/**
 * @brief Plays the board's turn sounds on this machine: "Step right up!" when the match starts,
 * "Your turn!" to the player whose turn starts, the drumroll when a minigame starts, and "Game over!".
 * Follows the board GameState's replicated turn state, so the host and every client hear them.
 */
UCLASS()
class CHAOSCARNIVAL_API UTurnSoundSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** @brief Listens to the board GameState's turn state. Other levels have none and stay quiet. */
	void HandleGameStateSet(AGameStateBase* GameState);

	UFUNCTION()
	void HandleTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber);

	/** @brief True if the player on this machine is the one whose turn it is. */
	bool IsLocalPlayersTurn(int32 ActivePlayerIndex) const;

	FDelegateHandle GameStateSetHandle;

	/** @brief The turn state last heard, so each sound plays once per change. */
	uint8 LastPhase = 0;
	int32 LastActivePlayer = INDEX_NONE;
	int32 LastRound = INDEX_NONE;

	/** @brief True once the first turn was announced. */
	bool bMatchStarted = false;
};

/**
 * @brief Gives every button in the game a click and a hover sound (UGameSounds::ButtonClick and ButtonHover),
 * in every menu and on every screen, Blueprint widgets included, without changing any widget.
 * It watches the mouse over this game's window and plays them for the button under it.
 */
UCLASS()
class CHAOSCARNIVAL_API UButtonSoundSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	friend class FButtonSoundListener;

	/** @brief Hears the mouse before any widget does, and never stops it. */
	TSharedPtr<IInputProcessor> Listener;
};
