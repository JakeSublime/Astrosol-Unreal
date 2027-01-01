#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

/** Triangles of a whole meteor mesh, copied on the game thread so a worker can cut them. */
struct FAstrosolMeteorSource
{
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<int32> Indices;

	static bool Read(UStaticMesh* Mesh, FAstrosolMeteorSource& Out);
};

struct FAstrosolMeteorVertex
{
	FVector P = FVector::ZeroVector;
	FVector N = FVector::UpVector;
};

/** The shared wall between two touching pieces. Triangles face from A toward B. */
struct FAstrosolMeteorWall
{
	int32 A = INDEX_NONE;
	int32 B = INDEX_NONE;
	FVector Normal = FVector::UpVector;
	double Area = 0.0;
	TArray<FVector> Tris;

	int32 Other(int32 Piece) const { return Piece == A ? B : A; }
};

struct FAstrosolMeteorPiece
{
	struct FCellFace
	{
		int32 Neighbor = INDEX_NONE;
		TArray<FVector> Poly;
	};

	FVector Seed = FVector::ZeroVector;
	FVector Centroid = FVector::ZeroVector;
	FBox Bounds = FBox(ForceInit);
	double Volume = 0.0;
	/** Index into FAstrosolMeteorShape::Blocks. */
	int32 Block = 0;
	/** Outer rock skin, three vertices per triangle. */
	TArray<FAstrosolMeteorVertex> Skin;
	/** Indices into FAstrosolMeteorShape::Walls. */
	TArray<int32> Walls;
	/** The convex cell this piece was cut with. */
	TArray<FCellFace> Cell;
};

/**
 * One meteor cut into a solid 3D puzzle. Every piece is closed, the pieces fill the whole
 * rock with no gaps, and the piece at a point is always the one with the nearest seed.
 * All values are in the meteor mesh's own units. Building is safe on a worker thread, and
 * the same key and size always give the same pieces.
 */
class FAstrosolMeteorShape
{
public:
	static TSharedRef<const FAstrosolMeteorShape, ESPMode::ThreadSafe> Build(const FAstrosolMeteorSource& Source, uint64 Key, double Step);

	TArray<FAstrosolMeteorPiece> Pieces;
	TArray<FAstrosolMeteorWall> Walls;
	/** Neighbouring pieces drawn together, so one mine redraws a small part of a big meteor. */
	TArray<TArray<int32>> Blocks;
	double Step = 100.0;
	double BuildMs = 0.0;
	/** Empty when every piece came out closed and the volumes add up. */
	FString Problem;

	/** Two pieces hold each other up only when they share more than a sliver. */
	bool WallHolds(const FAstrosolMeteorWall& Wall) const { return Wall.Area > 0.05 * Step * Step; }

	/** Mesh of a block's pieces not in Removed: outer skin plus the walls left open by removed pieces. */
	void BlockMesh(int32 Block, const TSet<int32>& Removed, TArray<FVector>& Positions, TArray<FVector>& Normals, TArray<int32>& Indices) const;

	/** Half 0 is the full piece. Half 1 is below the split plane, half 2 above. */
	void PieceMesh(int32 Piece, int32 Half, TArray<FVector>& Positions, TArray<FVector>& Normals, TArray<int32>& Indices) const;
	void SplitPlane(int32 Piece, FVector& Normal, double& Distance) const;

	/** A small convex hull around the points, pulled in so a loose piece does not wedge. */
	static void Hull(const TArray<FVector>& Positions, double Shrink, TArray<FVector>& Out);

private:
	struct FTet
	{
		FVector N[4];
		double D[4];
		FBox Box;
	};

	void AppendPiece(int32 Piece, TArray<FAstrosolMeteorVertex>& Out) const;
	void AppendFan(const TArray<FVector>& Poly, const FVector& Outward, TArray<FVector>& Out) const;
	/** Appends the part of a flat polygon that lies inside the rock. */
	void ClipToRock(const TArray<FVector>& Poly, const FVector& Outward, TArray<FVector>& Out) const;
	bool InsideRock(const FVector& Point) const;

	// The rock is star shaped about its own origin, so it is exactly this set of tetrahedra.
	TArray<FTet> Tets;
	// 1 when cross(B - A, C - A) faces out of the rock in this mesh's winding, else -1.
	double Winding = 1.0;
};
