#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoardMonsterManager.generated.h"

class ABoardMonster;
class AGallowgrin;
class AKnellmare;
class AThornmantle;
class ATileManager;
class ATurnManager;
class AChaosCarnivalPlayerState;
class UMaterialInterface;

/** @brief Forward routes in breadth-first order. The origin is its own parent and has distance zero. */
struct FMonsterRoutes
{
	TArray<AActor*> Tiles;
	TMap<AActor*, AActor*> Parent;
	TMap<AActor*, int32> Distance;

	/** @return The first tile on a shortest path, or null for the origin or an unreachable destination. */
	AActor* NextStep(AActor* Destination) const;
};

/**
 * @brief Coordinates monster actions with the board's turn phases.
 *
 * Place one manager in the level and assign its tile lists. The turn manager connects it on the server.
 * The server runs one monster at a time and replicates the roster, active monster and blocked tiles.
 * Each machine uses those updates to refresh rescue tiles, available paths and the HUD.
 */
UCLASS()
class CHAOSCARNIVAL_API ABoardMonsterManager : public AActor
{
	GENERATED_BODY()
public:
	ABoardMonsterManager();

	/** @brief Clears any previous encounter and listens for eliminations on this board. */
	void Connect(ATurnManager* Board, ATileManager* Tiles);

	/**
	 * @brief After traps resolve, try to spawn a monster and queue all non-blocking monsters, newest first.
	 * @return True if the manager took over the landing. The caller must then skip its own ResolveBoardLanding call.
	 */
	bool StartLanding(AChaosCarnivalPlayerState* Player);

	/**
	 * @brief Gives lined-up chargers and ready hunters another action before a turn change or tile minigame.
	 * @param OnFinished Continuation to run when the queue drains. Replaces the previous one if an action is underway.
	 * @return True if the caller should return now. False means it can continue immediately.
	 */
	bool FinishPendingAttacks(FSimpleDelegate OnFinished);

	/** @brief Reaching a rescue tile defeats every Gallowgrin, even when the player still has steps left. */
	void ReachedTile(AActor* Tile);

	/** @brief Passes the number of the round just completed to each remaining monster. */
	void CompleteRound(int32 Round);

	/** @brief Removes all owned monsters and blocks. Pass false on match reset to discard the pending continuation. */
	void ResetMonsters(bool bResumeLanding = true);

	/** @brief Starts the next queued action or returns control to the turn manager when the queue is empty. */
	void FinishAction();

	/** @brief Drops a monster from play, releases its block and advances the queue if it was acting. */
	void Retire(ABoardMonster& Monster);

	/** @brief Cancels the queue and its continuation when the turn leaves MonsterActing early. */
	void InterruptAction();

	/** @brief Logs a board event and sends it to the players' sabotage feed. */
	void Notify(const FText& Message);

	/** @brief Updates the replicated block list and refreshes path choices on the server. */
	void SetTileBlocked(AActor* Tile, bool bBlocked);

	/** @return True if the active player's item-choice request hit the specified hunter in the current round. */
	bool Strike(APlayerController* Player, ABoardMonster* Expected, int32 Round);

	/** @brief Signals that the HUD should reread the roster or a monster's status. */
	FSimpleMulticastDelegate OnStatusChanged;

	/** @return Whether this player has a pawn and a tile and is still eligible to be targeted. */
	bool IsStandingPlayer(int32 Index) const;

	/** @return Whether a player pawn holds this tile, including a pawn left behind after elimination. */
	bool Occupied(AActor* Tile) const;

	/** @brief Follows outgoing links. A portal entrance leads only to its walkable exit. */
	TArray<AActor*> Neighbors(AActor* Tile) const;

	/**
	 * @brief Finds shortest paths by tile count, following the board's directed links and forced portals.
	 * @param From Origin tile. A blocked or excluded origin yields an empty result.
	 * @param Exclude Treat this tile as blocked to test a proposed closure.
	 * @param AvoidPlayers Skip occupied intermediate tiles while still allowing an occupied goal.
	 * @param Goal Stop the search when this tile is processed. Leave null to explore all reachable tiles.
	 */
	FMonsterRoutes Routes(AActor* From, AActor* Exclude = nullptr, bool AvoidPlayers = false, AActor* Goal = nullptr) const;

	/** @brief Checks occupancy, access to essential tiles and dead ends. Ignores Blocker itself during revalidation. */
	bool SafeToBlock(AActor* Tile, const ABoardMonster* Blocker = nullptr) const;

	/** @return A random safe tile from BlockableTiles, or null if none qualify. */
	AActor* PickBlockTile() const;

	/** @brief Prefers configured spawns with a clear approach and, for Knellmare, enough distance to charge. */
	AActor* PickSpawn(AActor* Target, bool Charger) const;

	/** @return A random forward tile in range without a player, activation trigger or portal entrance, or null. */
	AActor* PickLaunchTile(AActor* From) const;

	/** @brief Landing here triggers a weighted spawn attempt. Passing through does not trigger one. */
	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> ActivationTiles;
	/** @brief Tiles that defeat all hunters. Their material shows whether any hunters remain. */
	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> RescueTiles;
	/** @brief The only tiles Thornmantle may close. Each must still pass SafeToBlock. */
	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> BlockableTiles;
	/** @brief Preferred hunter and charger spawns. The search can fall back to other tiles reachable from start. */
	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> SpawnTiles;

	/** @brief Relative chance to spawn Gallowgrin. Zero disables this choice. */
	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0"))
	float GallowgrinWeight = 1;
	/** @brief Relative chance to spawn Knellmare. Zero disables this choice. */
	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0"))
	float KnellmareWeight = 1;
	/** @brief Relative chance to spawn Thornmantle. Zero disables this choice. */
	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0"))
	float ThornmantleWeight = 1;
	/** Time to show all players the spawn tile before the monster acts. Zero disables the cutaway. */
	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0", Units="s"))
	float SpawnCameraSeconds = 2.f;
	UPROPERTY(EditAnywhere, Category="Gallowgrin")
	TSubclassOf<AGallowgrin> HunterClass;
	/** @brief Starting HP for each new hunter. */
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 HunterHealth = 30;
	/** @brief Damage dealt to the target by a bite. */
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 HunterDamage = 10;
	/** @brief Pursuit speed between ordinary tiles in cm/s. Portals use a fixed travel time. */
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1", Units="cm/s"))
	float HunterSpeed = 650;
	/** @brief Maximum tile steps per hunt action. A pending hunt can resume before the turn changes. */
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 HuntStepsPerLanding = 3;
	/** Minimum number of board landings between successful hits. */
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 AttackEveryLandings = 2;
	/** @brief HP a hunter loses when a player successfully strikes it. */
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 PlayerStrikeDamage = 10;
	UPROPERTY(EditAnywhere, Category="Knellmare")
	TSubclassOf<AKnellmare> ChargerClass;
	/** @brief Acceleration along the charge route in cm/s squared. */
	UPROPERTY(EditAnywhere, Category="Knellmare", meta=(ClampMin="1"))
	float ChargeAcceleration = 1400;
	/** @brief Speed limit along the charge route in cm/s. */
	UPROPERTY(EditAnywhere, Category="Knellmare", meta=(ClampMin="1"))
	float ChargeMaxSpeed = 1300;
	/** Run-up length before Knellmare reaches its charging state. */
	UPROPERTY(EditAnywhere, Category="Knellmare", meta=(ClampMin="1", Units="cm"))
	float ChargeDistance = 400;
	/** Maximum forward graph distance for the randomly chosen landing. */
	UPROPERTY(EditAnywhere, Category="Knellmare", meta=(ClampMin="1"))
	int32 KnockbackRangeTiles = 12;
	UPROPERTY(EditAnywhere, Category="Thornmantle")
	TSubclassOf<AThornmantle> BlockerClass;
	/** @brief Full rounds to keep a tile closed after the round in which Thornmantle appears. */
	UPROPERTY(EditAnywhere, Category="Thornmantle", meta=(ClampMin="1"))
	int32 BlockingRounds = 2;

	/** @brief Monsters still in play, in spawn order. Retired actors can still be animating off the board. */
	UPROPERTY(ReplicatedUsing=RefreshMonsters, BlueprintReadOnly, Category="Monsters")
	TArray<TObjectPtr<ABoardMonster>> Monsters;
	/** The monster taking its action, or the most recent survivor between landings. */
	UPROPERTY(ReplicatedUsing=RefreshStatus, BlueprintReadOnly, Category="Monsters")
	TObjectPtr<ABoardMonster> ActiveMonster;
	UFUNCTION()
	void RefreshStatus() { OnStatusChanged.Broadcast(); }
	/** @brief Each machine applies these closures to local tile tags and invalidates cached paths. */
	UPROPERTY(ReplicatedUsing=OnRep_BlockedTiles, BlueprintReadOnly, Category="Monsters")
	TArray<TObjectPtr<AActor>> BlockedTiles;
	UPROPERTY(Transient)
	TObjectPtr<ATurnManager> Turns;
	UPROPERTY(Transient)
	TObjectPtr<ATileManager> TileManager;

protected:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	UPROPERTY()
	TObjectPtr<UMaterialInterface> RescueMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> InactiveRescueMaterial;
	bool HasGallowgrin() const;
	UFUNCTION()
	void RefreshMonsters();
	UFUNCTION()
	void OnRep_BlockedTiles();
	UFUNCTION()
	void MonsterRemoved(AActor* Monster);
	UFUNCTION()
	void PlayerOut(int32 Index);
	bool Activate(AChaosCarnivalPlayerState* Player);
	bool BeginQueuedActions(FSimpleDelegate OnFinished);
	bool HasMonsterAt(AActor* Tile, const ABoardMonster* Ignore = nullptr) const;
	TArray<TWeakObjectPtr<AActor>> AppliedBlocks;
	TArray<TWeakObjectPtr<ABoardMonster>> PendingActions;
	bool bActivating = false;
	bool bActionPending = false;
	FSimpleDelegate AfterActions;
};
