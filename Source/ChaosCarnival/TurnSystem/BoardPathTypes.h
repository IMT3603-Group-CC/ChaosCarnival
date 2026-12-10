#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"
#include "BoardPathTypes.generated.h"

class AActor;

/**
 * @brief Where a path at a board fork lies compared with the other paths there, as seen walking into the fork.
 */
UENUM(BlueprintType)
enum class EBoardPathDirection : uint8
{
	Left,
	Straight,
	Right
};

/**
 * @brief One path the player can take at a fork, ready to show as a button.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FBoardPathOption
{
	GENERATED_BODY()

	/** @brief The server's index for this path. Send it back with ChooseBoardPath. */
	UPROPERTY(BlueprintReadOnly, Category="Board Path")
	int32 ChoiceIndex = INDEX_NONE;

	/** @brief The tile this path leads to. Null if the tile could not be found on this machine. */
	UPROPERTY(BlueprintReadOnly, Category="Board Path")
	TObjectPtr<AActor> Tile = nullptr;

	/**
	 * @brief Left for the leftmost path, Right for the rightmost, Straight for the paths between them
	 * and for a path that is the only one.
	 */
	UPROPERTY(BlueprintReadOnly, Category="Board Path")
	EBoardPathDirection Direction = EBoardPathDirection::Straight;

	/**
	 * @brief Text for the button. One path: "Straight". Two: "Left", "Right". Three: "Left", "Straight", "Right".
	 * Four or more: "Left", "Path 2", "Path 3", ..., "Right".
	 */
	UPROPERTY(BlueprintReadOnly, Category="Board Path")
	FText Label;

	/** @brief How far to the right the path goes, from -1 (fully left) to 1 (fully right). Options are sorted by this. */
	UPROPERTY(BlueprintReadOnly, Category="Board Path")
	float SideScore = 0.f;
};

/**
 * @brief Turns the tiles at a fork into labelled options, sorted left to right as seen walking into the fork
 * (ATurnManager::GetHeadingIntoCurrentTile), not as the camera sees them: the board camera keeps one angle all game.
 * The labels compare the paths with each other, not with straight ahead, so a fork whose two
 * paths both bend left still offers Left and Right.
 * Pure math, so it can be tested without a world.
 */
struct CHAOSCARNIVAL_API FBoardPathDirections
{
	/**
	 * @brief How far to the right of the heading a target lies, ignoring height.
	 * @param From Where the paths start: the fork tile.
	 * @param To The tile the path leads to.
	 * @param HeadingRight The right vector of the way the player walked into the fork. Only its horizontal part is used.
	 * @return -1 (fully left) to 1 (fully right); 0 straight ahead or behind, or if From and To are the same spot.
	 */
	static float ComputeSideScore(const FVector& From, const FVector& To, const FVector& HeadingRight);

	/** @brief "Left", "Straight" or "Right". */
	static FText GetDirectionText(EBoardPathDirection Direction);

	/**
	 * @brief Builds one option per tile location, sorted left to right by SideScore, and labels them
	 * by their place in that order (see FBoardPathOption::Label). Paths with the same score keep the server's order.
	 * ChoiceIndex is the location's index in TileLocations; Tile is left null.
	 * @param From Where the paths start: the fork tile.
	 * @param HeadingRight The right vector of the way the player walked into the fork.
	 * @param TileLocations Where each path leads, in the server's choice order.
	 */
	static TArray<FBoardPathOption> MakeOptionsFromLocations(
		const FVector& From, const FVector& HeadingRight, const TArray<FVector>& TileLocations);

	/**
	 * @brief Builds one option per tile, sorted and labelled as MakeOptionsFromLocations does.
	 * A null tile scores 0, so it is sorted as if it were straight ahead.
	 * @param From Where the paths start: the fork tile.
	 * @param HeadingRight The right vector of the way the player walked into the fork.
	 * @param Tiles The tiles each path leads to, in the server's choice order.
	 */
	static TArray<FBoardPathOption> MakeOptions(
		const FVector& From, const FVector& HeadingRight, const TArray<AActor*>& Tiles);
};

/**
 * @brief Reads which tiles a board tile leads to. Tiles are Blueprints, so the links are found by property name.
 */
struct CHAOSCARNIVAL_API FBoardTileLinks
{
	static const FName ThornBlockTag;
	static bool IsWalkable(const AActor* Tile);
	/**
	 * @brief The tiles a player can move to next from this tile.
	 * Reads a "NextTile" actor property, or else a "NextTile" or "AdjacentSpaces" actor array.
	 * Logs a warning if the tile has none of them.
	 * @param Tile The tile to read.
	 * @return The next tiles in the order they are set on the tile, without duplicates or empty entries.
	 * Empty if Tile is null or is the end of a path.
	 */
	static TArray<AActor*> GetNextTiles(AActor* Tile);

	/**
	 * @brief The fewest steps from a tile to a tile with an actor tag, walking forward along the links.
	 * At a fork it takes the nearest such tile down any path. From itself does not count, so standing on
	 * a shop gives the distance to the next one; on a board that loops back to From, From counts when reached again.
	 * @param From The tile to start from, e.g. the player's current tile.
	 * @param Tag The actor tag to look for, e.g. ATurnManager::GetShopTileTag().
	 * @return The number of steps (1 is the next tile), or INDEX_NONE if From is null, Tag is None
	 * or no tile ahead has the tag.
	 */
	static int32 GetStepsToNextTileWithTag(AActor* From, FName Tag);
};
