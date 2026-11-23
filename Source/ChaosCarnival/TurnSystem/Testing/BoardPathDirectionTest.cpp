#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TurnSystem/BoardPathTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardPathDirectionTest,
	"ChaosCarnival.Board.PathDirections",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Checks how fork paths are sorted and labelled relative to a right vector (in the game, the way the player walked
 * into the fork): left-to-right sorting by side score, labels by place among the paths (1: Straight, 2: Left/Right,
 * 3: Left/Straight/Right, 4+: Left, Path 2, ..., Right), and that ChoiceIndex always points back to the server's order.
 */
bool FBoardPathDirectionTest::RunTest(const FString& Parameters)
{
	// Looking along +X: the right is +Y (Unreal is left-handed, Z up), so -Y is left.
	const FVector From(0.f, 0.f, 0.f);
	const FVector RightAlongY(0.f, 1.f, 0.f);
	constexpr float ScoreTolerance = 1.e-4f;

	auto LabelOf = [](const FBoardPathOption& Option) { return Option.Label.ToString(); };

	// Side scores: -1 fully left, 1 fully right, 0 ahead, behind or on the same spot.
	{
		TestEqual(TEXT("Fully right scores 1"),
			FBoardPathDirections::ComputeSideScore(From, FVector(0.f, 100.f, 0.f), RightAlongY), 1.f, ScoreTolerance);
		TestEqual(TEXT("Fully left scores -1"),
			FBoardPathDirections::ComputeSideScore(From, FVector(0.f, -100.f, 0.f), RightAlongY), -1.f, ScoreTolerance);
		TestEqual(TEXT("Ahead scores 0"),
			FBoardPathDirections::ComputeSideScore(From, FVector(100.f, 0.f, 0.f), RightAlongY), 0.f, ScoreTolerance);
		TestEqual(TEXT("Behind scores 0"),
			FBoardPathDirections::ComputeSideScore(From, FVector(-100.f, 0.f, 0.f), RightAlongY), 0.f, ScoreTolerance);
		TestEqual(TEXT("Same spot scores 0"),
			FBoardPathDirections::ComputeSideScore(From, From, RightAlongY), 0.f, ScoreTolerance);
	}

	// One path is Straight, wherever it goes.
	{
		const TArray<FBoardPathOption> RightOnly =
			FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, { FVector(0.f, 100.f, 0.f) });
		if (TestEqual(TEXT("One option"), RightOnly.Num(), 1))
		{
			TestEqual(TEXT("A single path to the right is Straight"), LabelOf(RightOnly[0]), FString(TEXT("Straight")));
			TestEqual(TEXT("A single path has direction Straight"), RightOnly[0].Direction, EBoardPathDirection::Straight);
			TestEqual(TEXT("A single path keeps its server index"), RightOnly[0].ChoiceIndex, 0);
			TestTrue(TEXT("Its score still says right"), RightOnly[0].SideScore > 0.f);
		}

		const TArray<FBoardPathOption> LeftOnly =
			FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, { FVector(100.f, -100.f, 0.f) });
		if (TestEqual(TEXT("One option"), LeftOnly.Num(), 1))
		{
			TestEqual(TEXT("A single path to the left is Straight"), LabelOf(LeftOnly[0]), FString(TEXT("Straight")));
		}
	}

	// Two paths, one each side: the lower score is Left, the higher is Right.
	{
		const TArray<FVector> Tiles = {
			FVector(100.f, 100.f, 0.f),    // server index 0: right
			FVector(100.f, -100.f, 0.f),   // server index 1: left
		};
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Two options"), Options.Num(), 2))
		{
			TestEqual(TEXT("Left first"), LabelOf(Options[0]), FString(TEXT("Left")));
			TestEqual(TEXT("Left has direction Left"), Options[0].Direction, EBoardPathDirection::Left);
			TestEqual(TEXT("Left keeps its server index"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Right last"), LabelOf(Options[1]), FString(TEXT("Right")));
			TestEqual(TEXT("Right has direction Right"), Options[1].Direction, EBoardPathDirection::Right);
			TestEqual(TEXT("Right keeps its server index"), Options[1].ChoiceIndex, 0);
			TestTrue(TEXT("Option without actors has no tile"), Options[0].Tile == nullptr);
		}
	}

	// A fork where both tiles are up-left: still Left and Right, compared with each other.
	{
		const TArray<FVector> Tiles = {
			FVector(100.f, -30.f, 0.f),    // server index 0: ahead and a little left
			FVector(100.f, -100.f, 0.f),   // server index 1: further left
		};
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Two up-left options"), Options.Num(), 2))
		{
			TestTrue(TEXT("Both tiles are left of the player"), Options[0].SideScore < 0.f && Options[1].SideScore < 0.f);
			TestEqual(TEXT("Further left is Left"), LabelOf(Options[0]), FString(TEXT("Left")));
			TestEqual(TEXT("Left is the further-left tile"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Less left is Right"), LabelOf(Options[1]), FString(TEXT("Right")));
			TestEqual(TEXT("Right has direction Right"), Options[1].Direction, EBoardPathDirection::Right);
			TestEqual(TEXT("Right is the less-left tile"), Options[1].ChoiceIndex, 0);
		}
	}

	// The same both on the right.
	{
		const TArray<FVector> Tiles = { FVector(100.f, 100.f, 0.f), FVector(100.f, 30.f, 0.f) };
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Two up-right options"), Options.Num(), 2))
		{
			TestTrue(TEXT("Both tiles are right of the player"), Options[0].SideScore > 0.f && Options[1].SideScore > 0.f);
			TestEqual(TEXT("Less right is Left"), LabelOf(Options[0]), FString(TEXT("Left")));
			TestEqual(TEXT("Left is the less-right tile"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Further right is Right"), LabelOf(Options[1]), FString(TEXT("Right")));
		}
	}

	// Three paths, given in the order Right, Left, Straight: sorted to Left, Straight, Right.
	{
		const TArray<FVector> Tiles = {
			FVector(100.f, 100.f, 0.f),    // server index 0: right
			FVector(100.f, -100.f, 0.f),   // server index 1: left
			FVector(300.f, 0.f, 0.f),      // server index 2: straight
		};
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Three options"), Options.Num(), 3))
		{
			TestEqual(TEXT("Left label"), LabelOf(Options[0]), FString(TEXT("Left")));
			TestEqual(TEXT("Straight label"), LabelOf(Options[1]), FString(TEXT("Straight")));
			TestEqual(TEXT("Right label"), LabelOf(Options[2]), FString(TEXT("Right")));
			TestEqual(TEXT("Left direction"), Options[0].Direction, EBoardPathDirection::Left);
			TestEqual(TEXT("Straight direction"), Options[1].Direction, EBoardPathDirection::Straight);
			TestEqual(TEXT("Right direction"), Options[2].Direction, EBoardPathDirection::Right);
			TestEqual(TEXT("Left keeps its server index"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Straight keeps its server index"), Options[1].ChoiceIndex, 2);
			TestEqual(TEXT("Right keeps its server index"), Options[2].ChoiceIndex, 0);
		}
	}

	// Three paths all on the left are still Left, Straight, Right.
	{
		const TArray<FVector> Tiles = { FVector(100.f, -10.f, 0.f), FVector(0.f, -100.f, 0.f), FVector(100.f, -100.f, 0.f) };
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Three left options"), Options.Num(), 3))
		{
			TestTrue(TEXT("All three are left of the player"), Options[2].SideScore < 0.f);
			TestEqual(TEXT("Sideways tile is Left"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Diagonal tile is Straight"), Options[1].ChoiceIndex, 2);
			TestEqual(TEXT("Nearly ahead tile is Right"), Options[2].ChoiceIndex, 0);
			TestEqual(TEXT("Middle label"), LabelOf(Options[1]), FString(TEXT("Straight")));
		}
	}

	// Four paths: Left, Path 2, Path 3, Right; the middle ones have direction Straight.
	{
		const TArray<FVector> Tiles = {
			FVector(100.f, 100.f, 0.f),    // server index 0: diagonal right  -> Path 3
			FVector(0.f, -100.f, 0.f),     // server index 1: fully left      -> Left
			FVector(0.f, 100.f, 0.f),      // server index 2: fully right     -> Right
			FVector(100.f, -100.f, 0.f),   // server index 3: diagonal left   -> Path 2
		};
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Four options"), Options.Num(), 4))
		{
			TestEqual(TEXT("Four: first label"), LabelOf(Options[0]), FString(TEXT("Left")));
			TestEqual(TEXT("Four: second label"), LabelOf(Options[1]), FString(TEXT("Path 2")));
			TestEqual(TEXT("Four: third label"), LabelOf(Options[2]), FString(TEXT("Path 3")));
			TestEqual(TEXT("Four: fourth label"), LabelOf(Options[3]), FString(TEXT("Right")));
			TestEqual(TEXT("Four: first direction"), Options[0].Direction, EBoardPathDirection::Left);
			TestEqual(TEXT("Four: second direction"), Options[1].Direction, EBoardPathDirection::Straight);
			TestEqual(TEXT("Four: third direction"), Options[2].Direction, EBoardPathDirection::Straight);
			TestEqual(TEXT("Four: fourth direction"), Options[3].Direction, EBoardPathDirection::Right);
			TestEqual(TEXT("Four: Left is server index 1"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Four: Path 2 is server index 3"), Options[1].ChoiceIndex, 3);
			TestEqual(TEXT("Four: Path 3 is server index 0"), Options[2].ChoiceIndex, 0);
			TestEqual(TEXT("Four: Right is server index 2"), Options[3].ChoiceIndex, 2);
		}
	}

	// Five paths: Left, Path 2, Path 3, Path 4, Right.
	{
		const TArray<FVector> Tiles = {
			FVector(0.f, -100.f, 0.f), FVector(100.f, -100.f, 0.f), FVector(100.f, 0.f, 0.f),
			FVector(100.f, 100.f, 0.f), FVector(0.f, 100.f, 0.f),
		};
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Five options"), Options.Num(), 5))
		{
			const TCHAR* Expected[] = { TEXT("Left"), TEXT("Path 2"), TEXT("Path 3"), TEXT("Path 4"), TEXT("Right") };
			for (int32 Position = 0; Position < 5; ++Position)
			{
				TestEqual(*FString::Printf(TEXT("Five: label %d"), Position + 1), LabelOf(Options[Position]), FString(Expected[Position]));
				TestEqual(*FString::Printf(TEXT("Five: server index %d"), Position + 1), Options[Position].ChoiceIndex, Position);
			}
			TestEqual(TEXT("Five: Path 3 direction"), Options[2].Direction, EBoardPathDirection::Straight);
		}
	}

	// The fork bug: the pawn walks along +Y while the board camera looks along +X. Ranked against the camera, the right
	// turn lands in the middle and is called "Straight". Ranked against the heading, the path ahead is Straight.
	{
		const TArray<FVector> Tiles = {
			FVector(0.f, 300.f, 0.f),      // server index 0: straight ahead along +Y
			FVector(300.f, 0.f, 0.f),      // server index 1: a left turn (+X is on the left when walking along +Y)
			FVector(-300.f, 300.f, 0.f),   // server index 2: ahead and to the right
		};
		const FVector HeadingAlongYRight(-1.f, 0.f, 0.f);

		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, HeadingAlongYRight, Tiles);
		if (TestEqual(TEXT("Heading: three options"), Options.Num(), 3))
		{
			TestEqual(TEXT("Heading: the left turn is Left"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Heading: the path ahead is in the middle"), Options[1].ChoiceIndex, 0);
			TestEqual(TEXT("Heading: the path ahead is labelled Straight"), LabelOf(Options[1]), FString(TEXT("Straight")));
			TestEqual(TEXT("Heading: the right turn is Right"), Options[2].ChoiceIndex, 2);
		}

		const TArray<FBoardPathOption> CameraOptions = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Camera: three options"), CameraOptions.Num(), 3))
		{
			TestEqual(TEXT("Camera frame puts the right turn in the middle (the old bug)"), CameraOptions[1].ChoiceIndex, 2);
		}
	}

	// Height is ignored, and the camera's right vector does not need to be flat or normalized.
	{
		const TArray<FVector> Tiles = { FVector(100.f, 100.f, 500.f), FVector(100.f, -100.f, -500.f) };
		const TArray<FBoardPathOption> Options =
			FBoardPathDirections::MakeOptionsFromLocations(From, FVector(0.f, 2.f, 5.f), Tiles);
		if (TestEqual(TEXT("Two options"), Options.Num(), 2))
		{
			TestEqual(TEXT("Lowered tile on the left is Left"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("Raised tile on the right is Right"), Options[1].ChoiceIndex, 0);
			TestEqual(TEXT("Raised tile scores like a flat one"), Options[1].SideScore, 0.70710678f, ScoreTolerance);
		}
	}

	// A turned camera changes which side a tile is on: looking along +Y, the +X side is on the left.
	{
		const FVector RightWhenLookingAlongY = FRotator(0.f, 90.f, 0.f).RotateVector(FVector::RightVector);
		const TArray<FVector> Tiles = { FVector(-100.f, 100.f, 0.f), FVector(100.f, 100.f, 0.f) };
		const TArray<FBoardPathOption> Options =
			FBoardPathDirections::MakeOptionsFromLocations(From, RightWhenLookingAlongY, Tiles);
		if (TestEqual(TEXT("Two options"), Options.Num(), 2))
		{
			TestEqual(TEXT("+X tile is Left when looking along +Y"), Options[0].ChoiceIndex, 1);
			TestEqual(TEXT("-X tile is Right when looking along +Y"), Options[1].ChoiceIndex, 0);
		}
	}

	// Paths with the same score keep the server's order: the first is Left, the second Right.
	{
		const TArray<FVector> Tiles = { FVector(200.f, 0.f, 0.f), FVector(100.f, 0.f, 0.f) };
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, Tiles);
		if (TestEqual(TEXT("Two straight-ahead options"), Options.Num(), 2))
		{
			TestEqual(TEXT("Equal scores keep server order"), Options[0].ChoiceIndex, 0);
			TestEqual(TEXT("First of equal scores is Left"), LabelOf(Options[0]), FString(TEXT("Left")));
			TestEqual(TEXT("Second of equal scores is Right"), LabelOf(Options[1]), FString(TEXT("Right")));
		}
	}

	// No tiles, no options. A missing tile actor is still offered so the player can choose it;
	// it scores 0, as if straight ahead.
	{
		TestEqual(TEXT("No tiles gives no options"),
			FBoardPathDirections::MakeOptionsFromLocations(From, RightAlongY, TArray<FVector>()).Num(), 0);

		const TArray<AActor*> MissingTiles = { nullptr, nullptr };
		const TArray<FBoardPathOption> Options = FBoardPathDirections::MakeOptions(From, RightAlongY, MissingTiles);
		if (TestEqual(TEXT("Missing tiles are still offered"), Options.Num(), 2))
		{
			TestEqual(TEXT("Missing tile scores 0"), Options[0].SideScore, 0.f, ScoreTolerance);
			TestTrue(TEXT("Missing tile has no actor"), Options[0].Tile == nullptr && Options[1].Tile == nullptr);
			TestEqual(TEXT("Missing tiles keep server order"), Options[0].ChoiceIndex, 0);
			TestEqual(TEXT("First missing tile is Left"), LabelOf(Options[0]), FString(TEXT("Left")));
			TestEqual(TEXT("Second missing tile is Right"), LabelOf(Options[1]), FString(TEXT("Right")));
		}

		const TArray<AActor*> OneMissingTile = { nullptr };
		const TArray<FBoardPathOption> Single = FBoardPathDirections::MakeOptions(From, RightAlongY, OneMissingTile);
		if (TestEqual(TEXT("A single missing tile is offered"), Single.Num(), 1))
		{
			TestEqual(TEXT("A single missing tile is Straight"), LabelOf(Single[0]), FString(TEXT("Straight")));
		}
	}

	return true;
}

#endif
