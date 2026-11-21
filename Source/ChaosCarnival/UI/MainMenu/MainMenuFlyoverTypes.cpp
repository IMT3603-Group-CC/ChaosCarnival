#include "UI/MainMenu/MainMenuFlyoverTypes.h"
#include "Algo/BinarySearch.h"
#include "Math/RandomStream.h"

void FMenuFlyoverRoute::Reset()
{
	Points.Reset();
	Distances.Reset();
}

void FMenuFlyoverRoute::AddPoint(const FVector& Point)
{
	const double Distance = Points.IsEmpty() ? 0.0 : Distances.Last() + FVector::Dist(Points.Last(), Point);
	Points.Add(Point);
	Distances.Add(Distance);
}

FVector FMenuFlyoverRoute::SampleAtDistance(double Distance) const
{
	if (Points.IsEmpty())
	{
		return FVector::ZeroVector;
	}
	if (Distance <= 0.0 || Points.Num() == 1)
	{
		return Points[0];
	}
	if (Distance >= GetLength())
	{
		return Points.Last();
	}

	// The first point further along than Distance ends the segment Distance lies on.
	const int32 End = FMath::Clamp(Algo::UpperBound(Distances, Distance), 1, Points.Num() - 1);
	const int32 Start = End - 1;
	const double SegmentLength = Distances[End] - Distances[Start];
	if (SegmentLength <= UE_KINDA_SMALL_NUMBER)
	{
		return Points[End];
	}
	return FMath::Lerp(Points[Start], Points[End], (Distance - Distances[Start]) / SegmentLength);
}

double FMenuFlyoverRoute::TrimBefore(double Distance)
{
	// Keep the last point at or before Distance, so the segment Distance lies on stays whole.
	const int32 Keep = Algo::UpperBound(Distances, Distance) - 1;
	if (Keep <= 0)
	{
		return 0.0;
	}

	const double Removed = Distances[Keep];
	Points.RemoveAt(0, Keep);
	Distances.RemoveAt(0, Keep);
	for (double& PointDistance : Distances)
	{
		PointDistance -= Removed;
	}
	return Removed;
}

int32 FMenuFlyoverMath::PickLeastVisited(TConstArrayView<int32> VisitCounts, FRandomStream& Random)
{
	if (VisitCounts.IsEmpty())
	{
		return INDEX_NONE;
	}

	int32 Fewest = VisitCounts[0];
	for (const int32 Count : VisitCounts)
	{
		Fewest = FMath::Min(Fewest, Count);
	}

	TArray<int32, TInlineAllocator<8>> Ties;
	for (int32 Index = 0; Index < VisitCounts.Num(); ++Index)
	{
		if (VisitCounts[Index] == Fewest)
		{
			Ties.Add(Index);
		}
	}
	return Ties[Random.RandHelper(Ties.Num())];
}

int32 FMenuFlyoverMath::PickSweepDestination(
	TConstArrayView<FMenuFlyoverTile> Tiles,
	TConstArrayView<int32> VisitCounts,
	const FVector& From,
	int32 MaxFreshTiles)
{
	if (Tiles.Num() != VisitCounts.Num())
	{
		return INDEX_NONE;
	}

	// Tiles that lead nowhere can't start a flight along the paths.
	int32 Fewest = MAX_int32;
	for (int32 Index = 0; Index < Tiles.Num(); ++Index)
	{
		if (!Tiles[Index].Next.IsEmpty())
		{
			Fewest = FMath::Min(Fewest, VisitCounts[Index]);
		}
	}

	// How many least-visited tiles in a row the camera would fly from this tile, following the least visited branch
	// at forks (the first one on ties) as the camera does.
	auto CountFreshTilesAhead = [&](int32 Start)
	{
		TArray<int32, TInlineAllocator<16>> Seen;
		int32 Current = Start;
		while (Seen.Num() < MaxFreshTiles && VisitCounts[Current] <= Fewest && !Seen.Contains(Current))
		{
			Seen.Add(Current);

			int32 LeastVisitedNext = INDEX_NONE;
			for (const int32 Next : Tiles[Current].Next)
			{
				if (Tiles.IsValidIndex(Next) &&
					(LeastVisitedNext == INDEX_NONE || VisitCounts[Next] < VisitCounts[LeastVisitedNext]))
				{
					LeastVisitedNext = Next;
				}
			}
			if (LeastVisitedNext == INDEX_NONE)
			{
				break;
			}
			Current = LeastVisitedNext;
		}
		return Seen.Num();
	};

	int32 Best = INDEX_NONE;
	int32 BestFresh = -1;
	double BestDistanceSquared = -1.0;
	for (int32 Index = 0; Index < Tiles.Num(); ++Index)
	{
		if (Tiles[Index].Next.IsEmpty() || VisitCounts[Index] != Fewest)
		{
			continue;
		}

		const int32 Fresh = CountFreshTilesAhead(Index);
		const double DistanceSquared = FVector::DistSquared2D(Tiles[Index].Location, From);
		if (Fresh > BestFresh || (Fresh == BestFresh && DistanceSquared > BestDistanceSquared))
		{
			Best = Index;
			BestFresh = Fresh;
			BestDistanceSquared = DistanceSquared;
		}
	}
	return Best;
}

FMenuFlyoverPose FMenuFlyoverMath::EvaluateSweep(
	const FMenuFlyoverPose& From,
	const FMenuFlyoverPose& To,
	const FVector& Center,
	float Alpha,
	float Lift,
	float Bulge)
{
	const double A = FMath::Clamp(static_cast<double>(Alpha), 0.0, 1.0);

	// The horizontal circle around Center, in polar coordinates.
	const FVector2D FromOffset(From.Location.X - Center.X, From.Location.Y - Center.Y);
	const FVector2D ToOffset(To.Location.X - Center.X, To.Location.Y - Center.Y);
	const double FromRadius = FromOffset.Size();
	const double ToRadius = ToOffset.Size();

	// A pose right above Center has no angle of its own, so it takes the other pose's angle.
	double FromAngle = FMath::Atan2(FromOffset.Y, FromOffset.X);
	double ToAngle = FMath::Atan2(ToOffset.Y, ToOffset.X);
	if (FromRadius <= UE_KINDA_SMALL_NUMBER)
	{
		FromAngle = ToAngle;
	}
	if (ToRadius <= UE_KINDA_SMALL_NUMBER)
	{
		ToAngle = FromAngle;
	}

	// 0 at both ends and 1 in the middle, so the ends land exactly on the poses.
	const double Middle = FMath::Sin(UE_DOUBLE_PI * A);

	const double Angle = FromAngle + FMath::FindDeltaAngleRadians(FromAngle, ToAngle) * A;
	const double Radius = FMath::Lerp(FromRadius, ToRadius, A) + Bulge * Middle;
	const double Height = FMath::Lerp(From.Location.Z, To.Location.Z, A) + Lift * Middle;

	FMenuFlyoverPose Pose;
	Pose.Location = FVector(
		Center.X + FMath::Cos(Angle) * Radius,
		Center.Y + FMath::Sin(Angle) * Radius,
		Height);

	// Look from the start target, over to Center in the middle of the arc, and on to the end target.
	Pose.LookAt = FMath::Lerp(FMath::Lerp(From.LookAt, To.LookAt, A), Center, Middle);
	return Pose;
}
