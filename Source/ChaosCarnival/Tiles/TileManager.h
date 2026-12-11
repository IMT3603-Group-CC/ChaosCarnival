#pragma once

#include "GameFramework/Actor.h"
#include "TileManager.generated.h"

class APlayerController;
class ATurnManager;
class AChaosCarnivalPlayerState;
class UMaterialInterface;

/** One immediate landing effect. Override Apply in a Blueprint subclass to define a new effect. */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced)
class CHAOSCARNIVAL_API UBoardTileEffect : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category = "Tile")
	void Apply(ATurnManager* TurnManager, AActor* Tile, AChaosCarnivalPlayerState* Player);
};

/** Adds tickets, or removes up to the player's balance for a negative amount. */
UCLASS(meta = (DisplayName = "Change Tickets"))
class CHAOSCARNIVAL_API UBoardTicketEffect : public UBoardTileEffect
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tile")
	int32 Amount = 3;

	virtual void Apply_Implementation(ATurnManager* TurnManager, AActor* Tile, AChaosCarnivalPlayerState* Player) override;
};

USTRUCT(BlueprintType)
struct FBoardTileType
{
	GENERATED_BODY()

	/** Matches an entry in the board tile actor's Tags array. */
	UPROPERTY(EditAnywhere, Category = "Tile")
	FName TileTag;

	/** Run in list order when the active player lands on a matching tile. */
	UPROPERTY(EditAnywhere, Instanced, Category = "Tile")
	TArray<TObjectPtr<UBoardTileEffect>> Effects;
};

/** A forced one-way passage. All four references point to placed actors in the board level. */
USTRUCT(BlueprintType)
struct FBoardPortal
{
	GENERATED_BODY()

	UPROPERTY(EditInstanceOnly, Category = "Portal")
	TObjectPtr<AActor> EntranceTile;
	UPROPERTY(EditInstanceOnly, Category = "Portal")
	TObjectPtr<AActor> EntranceGate;
	UPROPERTY(EditInstanceOnly, Category = "Portal")
	TObjectPtr<AActor> ExitGate;
	UPROPERTY(EditInstanceOnly, Category = "Portal")
	TObjectPtr<AActor> ExitTile;
};

/** Configures additional landing effects for the board, grouped by tile tag. */
UCLASS(Blueprintable)
class CHAOSCARNIVAL_API ATileManager : public AActor
{
	GENERATED_BODY()

public:
	ATileManager();

	UPROPERTY(EditInstanceOnly, Category = "Tiles|Portal")
	FBoardPortal Portal;

	bool IsPortalEntrance(const AActor* Tile) const;

	/** One tile starts active at random. Each pickup moves the Joker to another random tile if available. */
	UPROPERTY(EditInstanceOnly, Category = "Tiles|Joker Cards")
	TArray<TObjectPtr<AActor>> JokerTiles;

	UPROPERTY(EditInstanceOnly, Category = "Tiles|Joker Cards")
	TObjectPtr<UMaterialInterface> ActiveJokerMaterial;

	UPROPERTY(EditInstanceOnly, Category = "Tiles|Joker Cards")
	TObjectPtr<UMaterialInterface> InactiveJokerMaterial;

	/** Landing on a tile with this actor tag starts a minigame. Add it to a tile in the level, or to a tile Blueprint's defaults. */
	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in")
	FName MinigameTileTag = TEXT("MinigameTile");

	/** Landing on a tile with this actor tag gives the player TileTicketAmount tickets. */
	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in")
	FName BlueTileTag = TEXT("BlueTile");

	/** Landing on a tile with this actor tag takes TileTicketAmount tickets, or all the player has if they have fewer. */
	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in")
	FName RedTileTag = TEXT("RedTile");

	/** The player sits out the next board round and its minigames. */
	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in")
	FName SuspensionTileTag = TEXT("SuspensionTile");

	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in")
	FName AnvilTileTag = TEXT("AnvilTile");

	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in")
	FName SwapTileTag = TEXT("SwapTile");

	/** Landing on a tile with this actor tag opens the shop for the player who landed there. */
	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in")
	FName ShopTileTag = TEXT("ShopTile");

	/** How many tickets a blue tile gives and a red tile takes. */
	UPROPERTY(EditAnywhere, Category = "Tiles|Built-in", meta = (ClampMin = "0"))
	int32 TileTicketAmount = 3;

	UPROPERTY(EditAnywhere, Category = "Tiles", meta = (TitleProperty = "TileTag"))
	TArray<FBoardTileType> TileTypes;

	/** Returns true when this landing requests a minigame. */
	bool ResolveLanding(ATurnManager& Turns, AActor* Tile, AChaosCarnivalPlayerState* Player, APlayerController* Controller);
	void ResolveTicketsAndShop(ATurnManager& Turns, AActor* Tile, AChaosCarnivalPlayerState* Player, APlayerController* Controller);

protected:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(VisibleInstanceOnly, ReplicatedUsing=RefreshJokerTiles, Category = "Tiles|Joker Cards")
	TObjectPtr<AActor> ActiveJokerTile;

	void PickActiveJokerTile();

	UFUNCTION()
	void RefreshJokerTiles();

	void ApplyLandingEffects(ATurnManager& Turns, AActor* Tile, AChaosCarnivalPlayerState* Player);
	friend class FJokerTileTest;
};
