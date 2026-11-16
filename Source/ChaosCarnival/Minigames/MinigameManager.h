#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MinigameManager.generated.h"

class AChaosCarnivalPlayerState;
class AMinigameBase;
class APawn;
class APlayerController;
class ULevelStreamingDynamic;
class UWorld;

/**
 * Delegate fired when the players have been moved into a minigame and it has started.
 *
 * @param Minigame The minigame that started
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FMinigameStarted,
	AMinigameBase*,
	Minigame
);

/**
 * Delegate fired when the minigame is over and the players are back on the board.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMinigameEnded);

/**
 * A player's board state, saved while they are away playing a minigame.
 * Tickets, health, Joker Cards and items stay on the player's PlayerState and board pawn, which are never destroyed.
 */
USTRUCT()
struct FBoardPlayer
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AChaosCarnivalPlayerState> Player;

	UPROPERTY()
	TObjectPtr<APlayerController> Controller;

	/** The pawn the player controls on the board. It waits on the board, hidden, until the player returns. */
	UPROPERTY()
	TObjectPtr<APawn> BoardPawn;

	/** Where the board pawn was standing. */
	FTransform BoardTransform;

	/** The board pawn's settings before it was parked, restored when the player returns. */
	bool bWasHidden = false;
	bool bCouldBeDamaged = true;
};

/**
 * The minigame level loaded on the server. Sent to clients so they load the same level.
 */
USTRUCT()
struct FMinigameLevelInstance
{
	GENERATED_BODY()

	/** The minigame level, or nothing while no minigame is loaded. */
	UPROPERTY()
	TSoftObjectPtr<UWorld> Level;

	/** The loaded level's name. It must be the same on the server and every client, or the minigame's actors can't be sent to clients. */
	UPROPERTY()
	FString InstanceName;
};

/**
 * Moves players from the board into a minigame, gives the rewards when it finishes, and returns them to the board.
 *
 * Put it in the board level and select it in the TurnManager's MinigameManager setting.
 * Each minigame is its own level with an AMinigameBase actor in it. The level is loaded into
 * the board world far away from the board, so the board and the match state stay loaded.
 * The server loads the level and every client loads the same level under the same name.
 */
UCLASS()
class CHAOSCARNIVAL_API AMinigameManager : public AActor
{
	GENERATED_BODY()

public:
	AMinigameManager();

	/**
	 * Picks a random minigame and starts loading its level. The players are moved into it once it has loaded.
	 *
	 * @return true if a minigame is loading; false if there are no minigame levels, one is already running, or there are no players
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	bool StartRandomMinigame();

	/** True from the moment a minigame starts loading. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	bool IsPlayingMinigame() const { return MinigameLevel != nullptr; }

	/** Gets the minigame being played, or nullptr while none is running or it is still loading. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	AMinigameBase* GetCurrentMinigame() const { return CurrentMinigame; }

	/** Fired when the players have been moved into a minigame and it has started. */
	UPROPERTY(BlueprintAssignable, Category = "Minigame")
	FMinigameStarted OnMinigameStarted;

	/** Fired when the minigame is over and the players are back on the board. The TurnManager listens for this. */
	UPROPERTY(BlueprintAssignable, Category = "Minigame")
	FMinigameEnded OnMinigameEnded;

protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** The minigames to pick from. Each level needs one minigame actor (a subclass of MinigameBase). */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	TArray<TSoftObjectPtr<UWorld>> MinigameLevels;

	/** Where minigame levels are loaded. Keep it far away from the board. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	FVector MinigameLocation = FVector(200000.f, 0.f, 0.f);

	/** Called when the minigame level has loaded and is visible. */
	UFUNCTION()
	void HandleMinigameLevelShown();

	/** Called when the minigame finishes. */
	UFUNCTION()
	void HandleMinigameFinished(AMinigameBase* Minigame);

	/** Gives each player a minigame pawn at their spawn point and has them control it. */
	TArray<AChaosCarnivalPlayerState*> MovePlayersIntoMinigame(const TArray<AChaosCarnivalPlayerState*>& Players);

	/** Gives each player the reward for their placement in the minigame. */
	void GiveRewards(const AMinigameBase& Minigame);

	/** Puts every player back in control of their board pawn where they left it, and unloads the minigame. */
	void ReturnPlayersToBoard();

	/** Saves the player's board state and parks their board pawn while they play the minigame. */
	void SaveBoardPlayer(AChaosCarnivalPlayerState* Player, APlayerController* Controller);

	/**
	 * Logs each player's Tickets, Joker Cards, health and board position, to check nothing is lost.
	 *
	 * @param When Describes when the log is made, e.g. "saved"
	 */
	void LogBoardPlayers(const TCHAR* When) const;

	/** Finds the minigame actor in the loaded minigame level. */
	AMinigameBase* FindMinigameInLevel() const;

	void UnloadMinigameLevel();

	/** Client only: loads or unloads the minigame level to match the server. */
	UFUNCTION()
	void OnRep_LoadedLevel();

	/** The minigame level the server has loaded, sent to clients. */
	UPROPERTY(Transient, ReplicatedUsing = OnRep_LoadedLevel)
	FMinigameLevelInstance LoadedLevel;

	/** Counts the minigames started, to give each loaded level a new name. */
	int32 MinigamesStarted = 0;

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> MinigameLevel;

	UPROPERTY(Transient)
	TObjectPtr<AMinigameBase> CurrentMinigame;

	/** The pawns players control in the minigame. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> MinigamePawns;

	/** The board state of every player in the minigame. */
	UPROPERTY(Transient)
	TArray<FBoardPlayer> BoardPlayers;
};
