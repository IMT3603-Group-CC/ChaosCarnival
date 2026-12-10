#include "TurnSystem/BoardPathTypes.h"
#include "GameFramework/Actor.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "BoardPath"

float FBoardPathDirections::ComputeSideScore(const FVector& From, const FVector& To, const FVector& HeadingRight)
{
	FVector Right2D = HeadingRight.GetSafeNormal2D();
	if (Right2D.IsNearlyZero())
	{
		// A right vector with no horizontal part says nothing about left and right. Use the world's right instead.
		Right2D = FVector::RightVector;
	}

	const FVector Direction2D = (To - From).GetSafeNormal2D();
	return static_cast<float>(FVector::DotProduct(Direction2D, Right2D));
}

FText FBoardPathDirections::GetDirectionText(EBoardPathDirection Direction)
{
	switch (Direction)
	{
	case EBoardPathDirection::Left:
		return LOCTEXT("Left", "Left");
	case EBoardPathDirection::Right:
		return LOCTEXT("Right", "Right");
	default:
		return LOCTEXT("Straight", "Straight");
	}
}

TArray<FBoardPathOption> FBoardPathDirections::MakeOptionsFromLocations(
	const FVector& From, const FVector& HeadingRight, const TArray<FVector>& TileLocations)
{
	TArray<FBoardPathOption> Options;
	Options.Reserve(TileLocations.Num());
	for (int32 Index = 0; Index < TileLocations.Num(); ++Index)
	{
		FBoardPathOption& Option = Options.AddDefaulted_GetRef();
		Option.ChoiceIndex = Index;
		Option.SideScore = ComputeSideScore(From, TileLocations[Index], HeadingRight);
	}

	// Left to right; paths that score the same keep the server's order.
	Options.StableSort([](const FBoardPathOption& A, const FBoardPathOption& B)
	{
		return A.SideScore < B.SideScore;
	});

	// Label by place in that order, not by angle: the leftmost path is Left and the rightmost is Right,
	// even if both lie on the same side of the player. A single path is Straight.
	const int32 Count = Options.Num();
	for (int32 Position = 0; Position < Count; ++Position)
	{
		FBoardPathOption& Option = Options[Position];
		if (Count > 1 && Position == 0)
		{
			Option.Direction = EBoardPathDirection::Left;
		}
		else if (Count > 1 && Position == Count - 1)
		{
			Option.Direction = EBoardPathDirection::Right;
		}
		else
		{
			Option.Direction = EBoardPathDirection::Straight;
		}

		// With three paths the middle one is "Straight"; with four or more the middle ones are
		// "Path 2", "Path 3", ... counting from the left.
		const bool bNumberedMiddle = Option.Direction == EBoardPathDirection::Straight && Count >= 4;
		Option.Label = bNumberedMiddle
			? FText::Format(LOCTEXT("MiddlePath", "Path {0}"), FText::AsNumber(Position + 1))
			: GetDirectionText(Option.Direction);
	}

	return Options;
}

TArray<FBoardPathOption> FBoardPathDirections::MakeOptions(
	const FVector& From, const FVector& HeadingRight, const TArray<AActor*>& Tiles)
{
	// A tile that did not resolve sits at From, so it scores 0 and is sorted as if it were straight ahead.
	TArray<FVector> TileLocations;
	TileLocations.Reserve(Tiles.Num());
	for (const AActor* Tile : Tiles)
	{
		TileLocations.Add(IsValid(Tile) ? Tile->GetActorLocation() : From);
	}

	TArray<FBoardPathOption> Options = MakeOptionsFromLocations(From, HeadingRight, TileLocations);
	for (FBoardPathOption& Option : Options)
	{
		AActor* Tile = Tiles[Option.ChoiceIndex];
		Option.Tile = IsValid(Tile) ? Tile : nullptr;
	}
	return Options;
}

const FName FBoardTileLinks::ThornBlockTag(TEXT("ThornmantleBlocked"));

bool FBoardTileLinks::IsWalkable(const AActor* Tile)
{
	return IsValid(Tile) && !Tile->ActorHasTag(ThornBlockTag) && !Tile->ActorHasTag(TEXT("BoardBlocked"));
}

TArray<AActor*> FBoardTileLinks::GetNextTiles(AActor* Tile)
{
	TArray<AActor*> Choices;
	if (!IsWalkable(Tile))
	{
		return Choices;
	}

	const FObjectPropertyBase* Property =
		FindFProperty<FObjectPropertyBase>(
			Tile->GetClass(),
			TEXT("NextTile")
		);

	if (Property)
	{
		if (AActor* Next = Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Tile)); IsWalkable(Next))
		{
			Choices.Add(Next);
		}
		return Choices;
	}

	const FArrayProperty* AdjacentSpaces = FindFProperty<FArrayProperty>(Tile->GetClass(), TEXT("NextTile"));
	if (!AdjacentSpaces)
	{
		AdjacentSpaces = FindFProperty<FArrayProperty>(Tile->GetClass(), TEXT("AdjacentSpaces"));
	}
	const FObjectPropertyBase* TileProperty = AdjacentSpaces ? CastField<FObjectPropertyBase>(AdjacentSpaces->Inner) : nullptr;
	if (TileProperty)
	{
		FScriptArrayHelper Links(AdjacentSpaces, AdjacentSpaces->ContainerPtrToValuePtr<void>(Tile));
		for (int32 Index = 0; Index < Links.Num(); ++Index)
		{
			AActor* Next = Cast<AActor>(TileProperty->GetObjectPropertyValue(Links.GetRawPtr(Index)));
			if (IsWalkable(Next))
			{
				Choices.AddUnique(Next);
			}
		}
		return Choices;
	}

	UE_LOG(LogTemp, Warning, TEXT("Tile %s needs NextTile or an AdjacentSpaces actor array."), *Tile->GetName());
	return Choices;
}

int32 FBoardTileLinks::GetStepsToNextTileWithTag(AActor* From, FName Tag)
{
	if (!IsValid(From) || Tag.IsNone())
	{
		return INDEX_NONE;
	}

	// Breadth first, one ring of tiles per step. From is not marked as visited, so a loop back to it is found.
	TSet<AActor*> Visited;
	TArray<AActor*> Ring = GetNextTiles(From);
	for (int32 Steps = 1; !Ring.IsEmpty(); ++Steps)
	{
		TArray<AActor*> NextRing;
		for (AActor* Tile : Ring)
		{
			bool bAlreadyVisited = false;
			Visited.Add(Tile, &bAlreadyVisited);
			if (bAlreadyVisited)
			{
				continue;
			}
			if (Tile->ActorHasTag(Tag))
			{
				return Steps;
			}
			NextRing.Append(GetNextTiles(Tile));
		}
		Ring = MoveTemp(NextRing);
	}
	return INDEX_NONE;
}

#undef LOCTEXT_NAMESPACE
