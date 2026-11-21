#pragma once

#include "CoreMinimal.h"

struct FRandomStream;

/**
 * @brief Where the main menu camera is and what it looks at.
 */
struct CHAOSCARNIVAL_API FMenuFlyoverPose
{
	FVector Location = FVector::ZeroVector;
	FVector LookAt = FVector::ForwardVector;
};

/**
 * @brief A board tile as the main menu camera sees it, copied out of the level so the flight needs no actor lookups.
 */
struct CHAOSCARNIVAL_API FMenuFlyoverTile
{
	FVector Location = FVector::ZeroVector;

	/** @brief Indices of the tiles this one leads to, in the same tile list. */
	TArray<int32> Next;
};

/**
 * @brief A line through tile positions that the main menu camera follows, sampled by distance from its first point.
 * Points are added at the end as the camera flies on, and points it has passed are trimmed off the front.
 * Pure math, so it can be tested without a world.
 */
struct CHAOSCARNIVAL_API FMenuFlyoverRoute
{
	/** @brief Removes every point. */
	void Reset();

	/** @brief Adds a point at the end of the route. */
	void AddPoint(const FVector& Point);

	/** @brief How many points the route has. */
	int32 Num() const { return Points.Num(); }

	/** @brief The length of the route from its first point to its last, in cm. 0 with fewer than two points. */
	double GetLength() const { return Distances.IsEmpty() ? 0.0 : Distances.Last(); }

	/**
	 * @brief The point this far along the route, on the straight line between two points.
	 * @param Distance cm from the first point. Clamped to the ends of the route.
	 * @return The point, or zero if the route is empty.
	 */
	FVector SampleAtDistance(double Distance) const;

	/**
	 * @brief Removes the points before Distance, keeping the point just before it so Distance stays on the route.
	 * Every distance on the route gets shorter by the returned length.
	 * @param Distance cm from the first point.
	 * @return The length removed from the front, in cm. Subtract it from distances kept by the caller.
	 */
	double TrimBefore(double Distance);

private:
	TArray<FVector> Points;

	/** For each point, its distance from the first point. */
	TArray<double> Distances;
};

/**
 * @brief Math for the main menu camera flight. Pure math, so it can be tested without a world.
 */
struct CHAOSCARNIVAL_API FMenuFlyoverMath
{
	/**
	 * @brief Picks the option visited the fewest times. Options that tie are picked at random.
	 * @param VisitCounts How many times each option has been visited.
	 * @param Random Picks between options that tie.
	 * @return The index of the picked option, or INDEX_NONE if there are no options.
	 */
	static int32 PickLeastVisited(TConstArrayView<int32> VisitCounts, FRandomStream& Random);

	/**
	 * @brief Picks where a sweep round the island lands: the start of the longest stretch of path flown least.
	 * Only tiles that lead somewhere and are among the least visited are considered. Of those, the one with the most
	 * least-visited tiles ahead of it (following the least visited branch at forks, up to MaxFreshTiles) wins,
	 * and of those the one furthest from From. So the camera does not land just before a stretch it has already flown.
	 * @param Tiles The board's tiles.
	 * @param VisitCounts How many times each tile has been flown, one per tile.
	 * @param From Where the camera is now. Only its horizontal position is used.
	 * @param MaxFreshTiles How far ahead to count least-visited tiles. Stretches longer than this count as equal.
	 * @return The tile index, or INDEX_NONE if no tile leads anywhere or the counts don't match the tiles.
	 */
	static int32 PickSweepDestination(
		TConstArrayView<FMenuFlyoverTile> Tiles,
		TConstArrayView<int32> VisitCounts,
		const FVector& From,
		int32 MaxFreshTiles);

	/**
	 * @brief A pose part way along an arc around Center, from one pose to another.
	 * The camera circles Center the shorter way round, keeping its distance from it (plus Bulge in the middle)
	 * and rising by Lift in the middle. It looks at Center in the middle and at the poses' own targets at the ends.
	 * @param From The pose at Alpha 0.
	 * @param To The pose at Alpha 1.
	 * @param Center The point to circle around. Only its horizontal position is used for the circle.
	 * @param Alpha How far along the arc, from 0 to 1. Clamped. Apply any easing before passing it in.
	 * @param Lift How much higher than a straight line between the poses the camera is in the middle, in cm.
	 * @param Bulge How much further from Center than a straight line between the poses the camera is in the middle, in cm.
	 * @return From at Alpha 0, To at Alpha 1.
	 */
	static FMenuFlyoverPose EvaluateSweep(
		const FMenuFlyoverPose& From,
		const FMenuFlyoverPose& To,
		const FVector& Center,
		float Alpha,
		float Lift,
		float Bulge);
};
