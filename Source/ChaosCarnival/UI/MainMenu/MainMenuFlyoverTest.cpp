#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Math/RandomStream.h"
#include "UI/MainMenu/MainMenuFlyoverTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMainMenuFlyoverTest,
	"ChaosCarnival.MainMenu.Flyover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Checks the main menu camera flight math: sampling the route by distance and trimming passed points,
 * picking the least visited branch at a fork, and the arc used for the intro swoop and the sweeps round the island.
 */
bool FMainMenuFlyoverTest::RunTest(const FString& Parameters)
{
	constexpr double Tolerance = 1.e-3;

	// Route: an L shape, 100 cm along X, then 200 cm along Y. 300 cm in all.
	{
		FMenuFlyoverRoute Route;
		TestEqual(TEXT("An empty route has no length"), Route.GetLength(), 0.0, Tolerance);
		TestEqual(TEXT("An empty route samples zero"), Route.SampleAtDistance(50.0), FVector::ZeroVector);

		Route.AddPoint(FVector(0.0, 0.0, 0.0));
		TestEqual(TEXT("One point has no length"), Route.GetLength(), 0.0, Tolerance);
		TestEqual(TEXT("One point samples that point"), Route.SampleAtDistance(50.0), FVector::ZeroVector);

		Route.AddPoint(FVector(100.0, 0.0, 0.0));
		Route.AddPoint(FVector(100.0, 200.0, 0.0));
		TestEqual(TEXT("Length adds up the segments"), Route.GetLength(), 300.0, Tolerance);

		TestTrue(TEXT("Distance 0 is the first point"),
			Route.SampleAtDistance(0.0).Equals(FVector(0.0, 0.0, 0.0), Tolerance));
		TestTrue(TEXT("Before the start clamps to the first point"),
			Route.SampleAtDistance(-50.0).Equals(FVector(0.0, 0.0, 0.0), Tolerance));
		TestTrue(TEXT("Middle of the first segment"),
			Route.SampleAtDistance(50.0).Equals(FVector(50.0, 0.0, 0.0), Tolerance));
		TestTrue(TEXT("Exactly on the corner"),
			Route.SampleAtDistance(100.0).Equals(FVector(100.0, 0.0, 0.0), Tolerance));
		TestTrue(TEXT("Middle of the second segment"),
			Route.SampleAtDistance(200.0).Equals(FVector(100.0, 100.0, 0.0), Tolerance));
		TestTrue(TEXT("Past the end clamps to the last point"),
			Route.SampleAtDistance(1000.0).Equals(FVector(100.0, 200.0, 0.0), Tolerance));

		// Trimming inside the first segment keeps everything, so that segment stays whole.
		TestEqual(TEXT("Nothing to trim inside the first segment"), Route.TrimBefore(50.0), 0.0, Tolerance);
		TestEqual(TEXT("All points kept"), Route.Num(), 3);

		// Trimming inside the second segment drops the first point.
		const double Removed = Route.TrimBefore(150.0);
		TestEqual(TEXT("Trim returns the length removed"), Removed, 100.0, Tolerance);
		TestEqual(TEXT("The passed point is gone"), Route.Num(), 2);
		TestEqual(TEXT("Length shrinks by the trimmed length"), Route.GetLength(), 200.0, Tolerance);
		TestTrue(TEXT("The same spot is found at the shifted distance"),
			Route.SampleAtDistance(150.0 - Removed).Equals(FVector(100.0, 50.0, 0.0), Tolerance));

		// Adding after a trim carries on from the new distances.
		Route.AddPoint(FVector(0.0, 200.0, 0.0));
		TestEqual(TEXT("Adding after a trim extends the length"), Route.GetLength(), 300.0, Tolerance);
		TestTrue(TEXT("The added segment samples correctly"),
			Route.SampleAtDistance(250.0).Equals(FVector(50.0, 200.0, 0.0), Tolerance));

		// Two points on the same spot don't break sampling.
		FMenuFlyoverRoute SameSpot;
		SameSpot.AddPoint(FVector(10.0, 0.0, 0.0));
		SameSpot.AddPoint(FVector(10.0, 0.0, 0.0));
		SameSpot.AddPoint(FVector(20.0, 0.0, 0.0));
		TestTrue(TEXT("A zero-length segment is skipped"),
			SameSpot.SampleAtDistance(5.0).Equals(FVector(15.0, 0.0, 0.0), Tolerance));
	}

	// Least visited branch.
	{
		FRandomStream Random(1234);
		TestEqual(TEXT("No options gives INDEX_NONE"),
			FMenuFlyoverMath::PickLeastVisited(TArray<int32>(), Random), static_cast<int32>(INDEX_NONE));
		TestEqual(TEXT("A single option is picked"),
			FMenuFlyoverMath::PickLeastVisited(TArray<int32>{ 7 }, Random), 0);
		TestEqual(TEXT("The least visited option is picked"),
			FMenuFlyoverMath::PickLeastVisited(TArray<int32>{ 3, 1, 2 }, Random), 1);

		// Ties: only tied options are picked, both get picked over many tries, and a seed repeats its picks.
		const TArray<int32> Tied = { 0, 5, 0 };
		FRandomStream First(42);
		FRandomStream Second(42);
		bool bPickedFirst = false;
		bool bPickedLast = false;
		bool bSameSequence = true;
		bool bOnlyTied = true;
		for (int32 Try = 0; Try < 64; ++Try)
		{
			const int32 Pick = FMenuFlyoverMath::PickLeastVisited(Tied, First);
			bSameSequence &= Pick == FMenuFlyoverMath::PickLeastVisited(Tied, Second);
			bOnlyTied &= Pick == 0 || Pick == 2;
			bPickedFirst |= Pick == 0;
			bPickedLast |= Pick == 2;
		}
		TestTrue(TEXT("A visited option is never picked over unvisited ones"), bOnlyTied);
		TestTrue(TEXT("Ties are picked at random: the first tied option comes up"), bPickedFirst);
		TestTrue(TEXT("Ties are picked at random: the last tied option comes up"), bPickedLast);
		TestTrue(TEXT("The same seed picks the same way"), bSameSequence);
	}

	// Where a sweep lands.
	{
		auto MakeTile = [](double X, TArray<int32> Next)
		{
			FMenuFlyoverTile Tile;
			Tile.Location = FVector(X, 0.0, 0.0);
			Tile.Next = MoveTemp(Next);
			return Tile;
		};

		// A loop 0 -> 1 -> 2 -> 3 -> 0, where 2 and 3 have been flown, and a branch 4 -> 5 that joins it at 0.
		const TArray<FMenuFlyoverTile> Loop = {
			MakeTile(0.0, { 1 }),
			MakeTile(100.0, { 2 }),
			MakeTile(200.0, { 3 }),
			MakeTile(300.0, { 0 }),
			MakeTile(-1000.0, { 5 }),
			MakeTile(-1100.0, { 0 }),
		};
		const TArray<int32> LoopVisits = { 0, 0, 1, 1, 0, 0 };

		// From 4 the camera flies 4, 5, 0, 1 before reaching flown tiles; from 0 only 0, 1.
		TestEqual(TEXT("Lands at the start of the longest unflown stretch"),
			FMenuFlyoverMath::PickSweepDestination(Loop, LoopVisits, FVector(300.0, 0.0, 0.0), 12), 4);
		TestEqual(TEXT("A longer unflown stretch beats being further away"),
			FMenuFlyoverMath::PickSweepDestination(Loop, LoopVisits, FVector(-1000.0, 0.0, 0.0), 12), 4);
		TestEqual(TEXT("Stretches longer than the limit count as equal, so the furthest of them wins"),
			FMenuFlyoverMath::PickSweepDestination(Loop, LoopVisits, FVector(300.0, 0.0, 0.0), 2), 5);

		// Two unflown lines of the same length, 0 -> 1 -> 2 and 3 -> 4 -> 2, ending at 2, which leads nowhere.
		const TArray<FMenuFlyoverTile> TwoLines = {
			MakeTile(0.0, { 1 }),
			MakeTile(100.0, { 2 }),
			MakeTile(5000.0, {}),
			MakeTile(-3000.0, { 4 }),
			MakeTile(-3100.0, { 2 }),
		};
		const TArray<int32> NoVisits = { 0, 0, 0, 0, 0 };
		TestEqual(TEXT("Equal stretches: the one further from the camera wins"),
			FMenuFlyoverMath::PickSweepDestination(TwoLines, NoVisits, FVector(100.0, 0.0, 0.0), 12), 3);
		TestEqual(TEXT("Equal stretches, camera on the other side"),
			FMenuFlyoverMath::PickSweepDestination(TwoLines, NoVisits, FVector(-3000.0, 0.0, 0.0), 12), 0);

		TestEqual(TEXT("No tiles gives INDEX_NONE"),
			FMenuFlyoverMath::PickSweepDestination({}, {}, FVector::ZeroVector, 12), static_cast<int32>(INDEX_NONE));
		TestEqual(TEXT("Counts that don't match the tiles give INDEX_NONE"),
			FMenuFlyoverMath::PickSweepDestination(Loop, NoVisits, FVector::ZeroVector, 12), static_cast<int32>(INDEX_NONE));
		TestEqual(TEXT("Only tiles that lead nowhere give INDEX_NONE"),
			FMenuFlyoverMath::PickSweepDestination({ MakeTile(0.0, {}) }, { 0 }, FVector::ZeroVector, 12),
			static_cast<int32>(INDEX_NONE));
	}

	// Sweep round the middle of the board.
	{
		const FVector Center(0.0, 0.0, 0.0);
		FMenuFlyoverPose From;
		From.Location = FVector(1000.0, 0.0, 500.0);
		From.LookAt = FVector(1000.0, 500.0, 0.0);
		FMenuFlyoverPose To;
		To.Location = FVector(0.0, 2000.0, 300.0);
		To.LookAt = FVector(-500.0, 2000.0, 0.0);
		constexpr float Lift = 1000.f;
		constexpr float Bulge = 400.f;

		const FMenuFlyoverPose Start = FMenuFlyoverMath::EvaluateSweep(From, To, Center, 0.f, Lift, Bulge);
		TestTrue(TEXT("Alpha 0 is at the start pose"), Start.Location.Equals(From.Location, Tolerance));
		TestTrue(TEXT("Alpha 0 looks at the start target"), Start.LookAt.Equals(From.LookAt, Tolerance));

		const FMenuFlyoverPose End = FMenuFlyoverMath::EvaluateSweep(From, To, Center, 1.f, Lift, Bulge);
		TestTrue(TEXT("Alpha 1 is at the end pose"), End.Location.Equals(To.Location, Tolerance));
		TestTrue(TEXT("Alpha 1 looks at the end target"), End.LookAt.Equals(To.LookAt, Tolerance));

		const FMenuFlyoverPose Past = FMenuFlyoverMath::EvaluateSweep(From, To, Center, 2.f, Lift, Bulge);
		TestTrue(TEXT("Alpha past 1 clamps to the end pose"), Past.Location.Equals(To.Location, Tolerance));

		const FMenuFlyoverPose Middle = FMenuFlyoverMath::EvaluateSweep(From, To, Center, 0.5f, Lift, Bulge);
		TestEqual(TEXT("The middle is lifted above the straight line"), Middle.Location.Z, 400.0 + Lift, Tolerance);
		TestEqual(TEXT("The middle swings out from the centre"), Middle.Location.Size2D(), 1500.0 + Bulge, Tolerance);
		TestTrue(TEXT("The middle is half way round the circle (45 degrees)"),
			FMath::IsNearlyEqual(Middle.Location.X, Middle.Location.Y, Tolerance));
		TestTrue(TEXT("The middle looks at the centre"), Middle.LookAt.Equals(Center, Tolerance));

		// The shorter way round: from +X to -Y is a quarter turn clockwise, not three quarters anticlockwise.
		FMenuFlyoverPose Below = To;
		Below.Location = FVector(0.0, -1000.0, 500.0);
		const FMenuFlyoverPose Short = FMenuFlyoverMath::EvaluateSweep(From, Below, Center, 0.5f, 0.f, 0.f);
		TestTrue(TEXT("Sweeps take the shorter way round"), Short.Location.X > 0.0 && Short.Location.Y < 0.0);

		// A pose right above the centre (the intro can start there) takes the other pose's angle.
		FMenuFlyoverPose Above;
		Above.Location = FVector(0.0, 0.0, 8000.0);
		Above.LookAt = Center;
		const FMenuFlyoverPose Descent = FMenuFlyoverMath::EvaluateSweep(Above, From, Center, 0.5f, 0.f, 0.f);
		TestTrue(TEXT("Starting above the centre heads straight for the end pose's side"),
			Descent.Location.X > 0.0 && FMath::IsNearlyZero(Descent.Location.Y, Tolerance));
	}

	return true;
}

#endif
