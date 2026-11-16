#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

/**
 * Helpers for building the round shapes of the Shrinking Carousel in code: the carousel floor and the circus tent.
 */
namespace CarouselMesh
{
	/**
	 * Gets a point on a circle around the actor's middle.
	 *
	 * @param Radius How far from the middle
	 * @param AngleDegrees Where on the circle, in degrees
	 * @param Z The height
	 */
	inline FVector PointAt(float Radius, float AngleDegrees, float Z)
	{
		const float Radians = FMath::DegreesToRadians(AngleDegrees);
		return FVector(Radius * FMath::Cos(Radians), Radius * FMath::Sin(Radians), Z);
	}

	/** The triangles of one mesh section, which has one material. */
	struct FMeshBuilder
	{
		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;

		int32 AddVertex(const FVector& Position, const FVector& Normal)
		{
			Normals.Add(Normal);
			UVs.Add(FVector2D(Position.X, Position.Y) / 100.0);
			return Vertices.Add(Position);
		}

		/** Adds a triangle that is seen from the side Facing points to. */
		void AddTriangle(int32 A, int32 B, int32 C, const FVector& Facing)
		{
			// Unreal draws a triangle on the side (C - A) x (B - A) points to.
			const FVector Front = FVector::CrossProduct(Vertices[C] - Vertices[A], Vertices[B] - Vertices[A]);
			if (FVector::DotProduct(Front, Facing) < 0.0)
			{
				Swap(B, C);
			}

			Triangles.Append({A, B, C});
		}

		/** Adds a flat triangle face. */
		void AddFlatTriangle(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& Normal)
		{
			AddTriangle(AddVertex(P0, Normal), AddVertex(P1, Normal), AddVertex(P2, Normal), Normal);
		}

		/** Adds a flat triangle that can be seen from both sides, like a flag. */
		void AddTwoSidedTriangle(const FVector& P0, const FVector& P1, const FVector& P2)
		{
			const FVector Normal = FVector::CrossProduct(P2 - P0, P1 - P0).GetSafeNormal();
			AddFlatTriangle(P0, P1, P2, Normal);
			AddFlatTriangle(P0, P1, P2, -Normal);
		}

		/** Adds a flat face with four corners, given in order around its edge. */
		void AddFlatQuad(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FVector& Normal)
		{
			const int32 V0 = AddVertex(P0, Normal);
			const int32 V1 = AddVertex(P1, Normal);
			const int32 V2 = AddVertex(P2, Normal);
			const int32 V3 = AddVertex(P3, Normal);
			AddTriangle(V0, V1, V2, Normal);
			AddTriangle(V0, V2, V3, Normal);
		}

		/**
		 * Adds a piece of a curved upright wall, shaded smoothly.
		 *
		 * @param Radius How far the wall is from the middle
		 * @param Angle0 Where the piece starts, in degrees
		 * @param Angle1 Where the piece ends, in degrees
		 * @param Top The height of the top of the wall
		 * @param Bottom The height of the bottom of the wall
		 * @param Outwards 1 to face away from the middle; -1 to face towards it
		 */
		void AddCurvedEdge(float Radius, float Angle0, float Angle1, float Top, float Bottom, float Outwards)
		{
			const FVector Normal0 = PointAt(1.f, Angle0, 0.f) * Outwards;
			const FVector Normal1 = PointAt(1.f, Angle1, 0.f) * Outwards;

			const int32 V0 = AddVertex(PointAt(Radius, Angle0, Top), Normal0);
			const int32 V1 = AddVertex(PointAt(Radius, Angle1, Top), Normal1);
			const int32 V2 = AddVertex(PointAt(Radius, Angle1, Bottom), Normal1);
			const int32 V3 = AddVertex(PointAt(Radius, Angle0, Bottom), Normal0);

			const FVector Facing = PointAt(1.f, (Angle0 + Angle1) * 0.5f, 0.f) * Outwards;
			AddTriangle(V0, V1, V2, Facing);
			AddTriangle(V0, V2, V3, Facing);
		}

		/** Puts these triangles into a section of a procedural mesh, without collision. */
		void CreateSection(UProceduralMeshComponent* Mesh, int32 SectionIndex) const
		{
			Mesh->CreateMeshSection_LinearColor(
				SectionIndex,
				Vertices,
				Triangles,
				Normals,
				UVs,
				TArray<FLinearColor>(),
				TArray<FProcMeshTangent>(),
				false
			);
		}
	};
}
