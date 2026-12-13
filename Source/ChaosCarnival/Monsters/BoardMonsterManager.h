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

// A breadth-first traversal of the directed board graph. The origin is its own parent.
struct FMonsterRoutes
{
	TArray<AActor*> Tiles;
	TMap<AActor*, AActor*> Parent;
	TMap<AActor*, int32> Distance;
	AActor* NextStep(AActor* Destination) const;
};

UCLASS()
class CHAOSCARNIVAL_API ABoardMonsterManager : public AActor
{
	GENERATED_BODY()
public:
	ABoardMonsterManager();
	void Connect(ATurnManager* Board, ATileManager* Tiles);
	bool StartLanding(AChaosCarnivalPlayerState* Player);
	bool FinishPendingAttacks(FSimpleDelegate OnFinished);
	void ReachedTile(AActor* Tile);
	void CompleteRound(int32 Round);
	void ResetMonsters(bool bResumeLanding = true);
	void FinishAction();
	void Retire(ABoardMonster& Monster);
	void InterruptAction();
	void Notify(const FText& Message);
	void SetTileBlocked(AActor* Tile, bool bBlocked);
	bool Strike(APlayerController* Player, ABoardMonster* Expected, int32 Round);
	FSimpleMulticastDelegate OnStatusChanged;
	bool IsStandingPlayer(int32 Index) const;
	bool Occupied(AActor* Tile) const;
	TArray<AActor*> Neighbors(AActor* Tile) const;
	FMonsterRoutes Routes(AActor* From, AActor* Exclude = nullptr, bool AvoidPlayers = false, AActor* Goal = nullptr) const;
	bool SafeToBlock(AActor* Tile, const ABoardMonster* Blocker = nullptr) const;
	AActor* PickBlockTile() const;
	AActor* PickSpawn(AActor* Target, bool Charger) const;
	AActor* PickLaunchTile(AActor* From) const;

	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> ActivationTiles;
	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> RescueTiles;
	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> BlockableTiles;
	UPROPERTY(EditInstanceOnly, Category="Monster Board")
	TArray<TObjectPtr<AActor>> SpawnTiles;

	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0"))
	float GallowgrinWeight = 1;
	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0"))
	float KnellmareWeight = 1;
	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0"))
	float ThornmantleWeight = 1;
	/** Time to show all players the spawn tile before the monster acts. Zero disables the cutaway. */
	UPROPERTY(EditAnywhere, Category="Activation", meta=(ClampMin="0", Units="s"))
	float SpawnCameraSeconds = 2.f;
	UPROPERTY(EditAnywhere, Category="Gallowgrin")
	TSubclassOf<AGallowgrin> HunterClass;
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 HunterHealth = 30;
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 HunterDamage = 10;
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1", Units="cm/s"))
	float HunterSpeed = 650;
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 HuntStepsPerLanding = 3;
	/** Minimum number of board landings between successful hits. */
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 AttackEveryLandings = 2;
	UPROPERTY(EditAnywhere, Category="Gallowgrin", meta=(ClampMin="1"))
	int32 PlayerStrikeDamage = 10;
	UPROPERTY(EditAnywhere, Category="Knellmare")
	TSubclassOf<AKnellmare> ChargerClass;
	UPROPERTY(EditAnywhere, Category="Knellmare", meta=(ClampMin="1"))
	float ChargeAcceleration = 1400;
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
	UPROPERTY(EditAnywhere, Category="Thornmantle", meta=(ClampMin="1"))
	int32 BlockingRounds = 2;

	UPROPERTY(ReplicatedUsing=RefreshMonsters, BlueprintReadOnly, Category="Monsters")
	TArray<TObjectPtr<ABoardMonster>> Monsters;
	/** The monster taking its action, or the most recent survivor between landings. */
	UPROPERTY(ReplicatedUsing=RefreshStatus, BlueprintReadOnly, Category="Monsters")
	TObjectPtr<ABoardMonster> ActiveMonster;
	UFUNCTION()
	void RefreshStatus() { OnStatusChanged.Broadcast(); }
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
