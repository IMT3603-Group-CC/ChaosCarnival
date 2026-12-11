#pragma once

#include "CoreMinimal.h"
#include "Minigames/MinigameTypes.h"
#include "GameFramework/Actor.h"
#include "MinigameManager.generated.h"

class AChaosCarnivalPlayerState;
class AMinigameBase;
class APawn;
class APlayerController;
class ULevelStreamingDynamic;
class UTentCurtainComponent;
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
 * Delegate fired on every player's machine when the ready-up screen opens or closes, or a player becomes ready.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMinigameReadyUpChanged);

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
 * Which minigame level is loaded, and where. Sent to every player's machine so they load the same level.
 */
USTRUCT()
struct FLoadedMinigameLevel
{
	GENERATED_BODY()

	/** The minigame level, or nothing while no minigame is loaded. */
	UPROPERTY()
	TSoftObjectPtr<UWorld> Level;

	/** The name the loaded copy gets. The same on every machine, so the minigame's actors can be sent to the players. */
	UPROPERTY()
	FString InstanceName;

	/** Where the level is loaded. */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;
};

/**
 * Moves players from the board into a minigame, gives the rewards when it finishes, and returns them to the board.
 *
 * Put it in the board level and select it in the TurnManager's MinigameManager setting.
 * Each minigame is its own level with an AMinigameBase actor in it. The level is loaded into
 * the board world far away from the board, so the board and the match state stay loaded.
 *
 * Players who are not in the minigame (eliminated players, players who only watch, players sitting it out) watch it
 * through the camera of a player who is, from behind the closed curtain until it closes again for the board.
 */
UCLASS()
class CHAOSCARNIVAL_API AMinigameManager : public AActor
{
	GENERATED_BODY()

public:
	AMinigameManager();

	/**
	 * Picks a random minigame that hasn't been played yet and starts loading its level.
	 * The players are moved into it once it has loaded. Once every minigame has been played, they can all be picked again.
	 *
	 * Skips the minigame if suspensions leave a player without an opponent.
	 * @return true if a minigame is loading
	 */
	UFUNCTION(BlueprintCallable, Category = "Minigame")
	bool StartRandomMinigame();

	/** Gets how many minigames are left to pick before every minigame can be picked again. Server only. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	int32 GetRemainingMinigameCount() const { return RemainingMinigameLevels.Num(); }

	/** True from the moment a minigame starts loading. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	bool IsPlayingMinigame() const { return MinigameLevel != nullptr; }

	/** Gets the minigame being played, or nullptr while none is running or it is still loading. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	AMinigameBase* GetCurrentMinigame() const { return CurrentMinigame; }

	/** Gets the circus tent curtain that hides the jump between the board and a minigame. */
	UFUNCTION(BlueprintPure, Category = "Minigame")
	UTentCurtainComponent* GetCurtain() const { return Curtain; }

	/** Fired when the curtain has opened on the minigame and it has started. */
	UPROPERTY(BlueprintAssignable, Category = "Minigame")
	FMinigameStarted OnMinigameStarted;

	/**
	 * Fired when the minigame is over, the players are back on the board and the curtain has opened again.
	 * The TurnManager listens for this.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Minigame")
	FMinigameEnded OnMinigameEnded;

	/** Fired when the ready-up screen opens or closes, or a player becomes ready. The ready-up widget listens for this. */
	UPROPERTY(BlueprintAssignable, Category = "Minigame|Ready Up")
	FMinigameReadyUpChanged OnReadyUpChanged;

	/** True while the minigame is loaded and waiting for the players to be ready. */
	UFUNCTION(BlueprintPure, Category = "Minigame|Ready Up")
	bool IsWaitingForReady() const { return ReadyUpPlayerCount > 0; }

	/** Gets the minigame the players are getting ready for, or nullptr while there is no ready-up. */
	UFUNCTION(BlueprintPure, Category = "Minigame|Ready Up")
	AMinigameBase* GetReadyUpMinigame() const { return IsWaitingForReady() ? FindMinigameInLevel() : nullptr; }

	/** Gets how many players have said they are ready. */
	UFUNCTION(BlueprintPure, Category = "Minigame|Ready Up")
	int32 GetReadyPlayerCount() const { return ReadyPlayers.Num(); }

	/** Gets how many players need to be ready before the minigame starts. */
	UFUNCTION(BlueprintPure, Category = "Minigame|Ready Up")
	int32 GetReadyUpPlayerCount() const { return ReadyUpPlayerCount; }

	/**
	 * True if the player has said they are ready.
	 *
	 * @param Player The player to check
	 */
	UFUNCTION(BlueprintPure, Category = "Minigame|Ready Up")
	bool IsPlayerReady(AChaosCarnivalPlayerState* Player) const { return ReadyPlayers.Contains(Player); }

	/**
	 * Server only: marks the player as ready. Starts the minigame once every player is ready.
	 *
	 * @param Player The player who is ready
	 */
	void SetPlayerReady(AChaosCarnivalPlayerState* Player);

	/**
	 * Server only: a player left the game (called from the GameMode's Logout, while their PlayerState is still valid).
	 * Stops the ready-up and the minigame from waiting for them, and removes their parked board pawn,
	 * so it doesn't come back onto the board when the others return. Anyone who watched them watches another player.
	 *
	 * @param Player The player who is leaving
	 */
	void HandlePlayerLeft(AChaosCarnivalPlayerState* Player);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** Displays the server's final rows on each local player's screen. An empty array dismisses the panels. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastSetStandings(const TArray<FMinigameStanding>& Standings);

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UResultWidget>> StandingsWidgets;

	friend class FMinigamePickListTest;
	friend class FMinigameCurtainTest;
	friend class FPlayerLeaveTest;
	friend class FMinigameWatchersTest;

	/** The minigames to pick from. Each level needs one minigame actor (a subclass of MinigameBase). */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	TArray<TSoftObjectPtr<UWorld>> MinigameLevels;

	/** Where minigame levels are loaded. Keep it far away from the board. */
	UPROPERTY(EditAnywhere, Category = "Minigame")
	FVector MinigameLocation = FVector(200000.f, 0.f, 0.f);

	/**
	 * The longest the server waits for the players' machines to load the minigame level.
	 * After that the minigame starts anyway, so one stuck player can't hold up everyone else.
	 */
	UPROPERTY(EditAnywhere, Category = "Minigame", meta = (ClampMin = "0", Units = "s"))
	float MaxClientLoadWait = 10.f;

	/** How long the minigame's name stays on the closed curtain, with the players already in the minigame behind it. */
	UPROPERTY(EditAnywhere, Category = "Minigame|Curtain", meta = (ClampMin = "0", Units = "s"))
	float NameHoldTime = 1.5f;

	/** How long the end of a minigame stays on screen before the curtain closes to go back to the board. */
	UPROPERTY(EditAnywhere, Category = "Minigame|Curtain", meta = (ClampMin = "0", Units = "s"))
	float FinishHoldTime = 4.0f;

	/**
	 * The curtain that closes on every player's screen while a minigame loads and while players move between the
	 * board and the minigame. Its open and close times are set on it.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Minigame|Curtain")
	TObjectPtr<UTentCurtainComponent> Curtain;

	/**
	 * The minigames not played yet in this cycle. Each pick removes one; when it is empty it is filled
	 * with every minigame again. Server only.
	 */
	UPROPERTY(Transient)
	TArray<TSoftObjectPtr<UWorld>> RemainingMinigameLevels;

	/**
	 * Takes a random minigame off RemainingMinigameLevels, refilling it with every minigame first if it is empty.
	 *
	 * @return The minigame level, or a null pointer if no minigame levels are set
	 */
	TSoftObjectPtr<UWorld> TakeNextMinigameLevel(int32 PlayerCount);

	/** Called when the minigame level has loaded and is visible on the server. Waits for the players' machines. */
	UFUNCTION()
	void HandleMinigameLevelShown();

	/** Starts the minigame once every player's machine has the level, or once MaxClientLoadWait has passed. */
	void StartWhenClientsLoaded();

	/** Opens the ready-up screen on every player's machine, and waits for every player to be ready. */
	void BeginReadyUp();

	/** Closes the ready-up screen and starts the minigame. */
	void FinishReadyUp();

	/** Starts the minigame if the ready-up is still open and every player still in it is ready. */
	void FinishReadyUpIfEveryoneReady();

	/** Finds the minigame in the loaded level and starts it behind the curtain. */
	void StartLoadedMinigame();

	/**
	 * Shows CurrentMinigame's name on the curtain and, once it is closed, moves the players in behind it.
	 * The curtain then opens and the minigame starts.
	 *
	 * @param Players The players to move into the minigame
	 */
	void StartMinigameBehindCurtain(const TArray<AChaosCarnivalPlayerState*>& Players);

	/** Behind the closed curtain: moves StartingPlayers into the minigame, then lets them read its name. */
	void MovePlayersInBehindCurtain();

	/** Opens the curtain on the minigame. The minigame starts once it is open. */
	void OpenCurtainOnMinigame();

	/** Starts the minigame, now the curtain is open, so none of its time is spent behind the curtain. */
	void BeginMinigame();

	/** Closes the curtain and returns the players to the board behind it. */
	void CloseCurtainForBoard();

	/** Tells the listeners the minigame is over, now the curtain is open on the board again. */
	void FinishReturnToBoard();

	/** True once every other player's machine has the minigame level loaded and visible. */
	bool HaveClientsLoadedMinigame() const;

	/** Called when the minigame finishes. */
	UFUNCTION()
	void HandleMinigameFinished(AMinigameBase* Minigame);

	/** Gives each player a minigame pawn at their spawn point and has them control it. */
	TArray<AChaosCarnivalPlayerState*> MovePlayersIntoMinigame(const TArray<AChaosCarnivalPlayerState*>& Players);

	/** Gives each player the reward for their placement in the minigame. */
	void GiveRewards(const AMinigameBase& Minigame);

	/**
	 * Puts every player back in control of their board pawn where they left it, unloads the minigame and opens the
	 * curtain on the board.
	 */
	void ReturnPlayersToBoard();

	/** Saves the player's board state and parks their board pawn while they play the minigame. */
	void SaveBoardPlayer(AChaosCarnivalPlayerState* Player, APlayerController* Controller);

	/**
	 * Behind the closed curtain, once the players are in the minigame: every other player watches it through the
	 * camera of a player who is in it. Their own pawn stays where it is.
	 */
	void ShowMinigameToWatchers();

	/**
	 * Points every watcher's camera at a player still in the minigame, for example again when the one they watched left.
	 * Keeps their view if nobody is left in the minigame.
	 */
	void PointWatchersAtMinigame();

	/** Behind the closed curtain: points every watcher's camera back at their own pawn, or their spectator camera. */
	void ReturnWatchersToBoard();

	/** Gets the minigame pawn of the first player still in the minigame, or nullptr if nobody is left. */
	APawn* FindPawnToWatch() const;

	/**
	 * Logs each player's Tickets, Joker Cards, health and board position, to check nothing is lost.
	 *
	 * @param When Describes when the log is made, e.g. "saved"
	 */
	void LogBoardPlayers(const TCHAR* When) const;

	/** Finds the minigame actor in the loaded minigame level. */
	AMinigameBase* FindMinigameInLevel() const;

	void UnloadMinigameLevel();

	/** Loads or unloads the minigame level on a player's machine, to match the server. */
	UFUNCTION()
	void OnRep_LoadedLevel();

	/** The minigame level loaded on the server. Every player's machine loads the same one. */
	UPROPERTY(ReplicatedUsing = OnRep_LoadedLevel)
	FLoadedMinigameLevel LoadedLevel;

	/** Tells this machine's ready-up widget that the ready-up changed. */
	UFUNCTION()
	void OnRep_ReadyUp();

	/** The players who have said they are ready. */
	UPROPERTY(ReplicatedUsing = OnRep_ReadyUp)
	TArray<TObjectPtr<AChaosCarnivalPlayerState>> ReadyPlayers;

	/** How many players need to be ready before the minigame starts. */
	UPROPERTY(ReplicatedUsing = OnRep_ReadyUp)
	int32 ReadyUpPlayerCount = 0;

	/** Counts the minigames loaded, so each loaded level gets its own name. Server only. */
	int32 LoadedLevelCount = 0;

	/** Checks whether the players' machines have loaded the minigame level. Server only. */
	FTimerHandle ClientLoadTimer;

	/** When the server started waiting for the players' machines. Server only. */
	double ClientLoadStartTime = 0.0;

	/** The loaded minigame level on this machine. */
	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> MinigameLevel;

	UPROPERTY(Transient)
	TObjectPtr<AMinigameBase> CurrentMinigame;

	/** The players being moved into the minigame, or waiting for it to start. Server only. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AChaosCarnivalPlayerState>> StartingPlayers;

	/** Waits while the minigame's name or the end of the minigame is shown. Server only. */
	FTimerHandle CurtainTimer;

	/** The pawns players control in the minigame. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> MinigamePawns;

	/** The board state of every player in the minigame. */
	UPROPERTY(Transient)
	TArray<FBoardPlayer> BoardPlayers;

	/** The players watching the minigame without playing in it. Server only. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<APlayerController>> Watchers;
};
