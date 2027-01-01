#include "AstrosolMeteorShape.h"

#include "Engine/StaticMesh.h"
#include "HAL/PlatformTime.h"
#include "StaticMeshResources.h"

namespace AstrosolMeteorShapePrivate
{
	constexpr double OnPlane = 1.e-5;

	/** Keeps the side of the plane where dot(N, p) <= D. */
	void ClipPoly(TArray<FVector>& Poly, TArray<FVector>& Scratch, const FVector& N, double D)
	{
		Scratch.Reset();
		const int32 Num = Poly.Num();
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FVector& P = Poly[Index];
			const FVector& Q = Poly[(Index + 1) % Num];
			const double Dp = (N | P) - D;
			const double Dq = (N | Q) - D;
			if (Dp <= OnPlane)
			{
				Scratch.Add(P);
			}
			if ((Dp < -OnPlane && Dq > OnPlane) || (Dp > OnPlane && Dq < -OnPlane))
			{
				Scratch.Add(P + (Q - P) * (Dp / (Dp - Dq)));
			}
		}
		Swap(Poly, Scratch);
		if (Poly.Num() < 3)
		{
			Poly.Reset();
		}
	}

	void ClipVerts(TArray<FAstrosolMeteorVertex>& Poly, TArray<FAstrosolMeteorVertex>& Scratch, const FVector& N, double D)
	{
		Scratch.Reset();
		const int32 Num = Poly.Num();
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FAstrosolMeteorVertex& P = Poly[Index];
			const FAstrosolMeteorVertex& Q = Poly[(Index + 1) % Num];
			const double Dp = (N | P.P) - D;
			const double Dq = (N | Q.P) - D;
			if (Dp <= OnPlane)
			{
				Scratch.Add(P);
			}
			if ((Dp < -OnPlane && Dq > OnPlane) || (Dp > OnPlane && Dq < -OnPlane))
			{
				const double T = Dp / (Dp - Dq);
				FAstrosolMeteorVertex Cut;
				Cut.P = P.P + (Q.P - P.P) * T;
				Cut.N = (P.N + (Q.N - P.N) * T).GetSafeNormal();
				Scratch.Add(Cut);
			}
		}
		Swap(Poly, Scratch);
		if (Poly.Num() < 3)
		{
			Poly.Reset();
		}
	}

	FVector AreaVector(const TArray<FVector>& Poly)
	{
		FVector Sum = FVector::ZeroVector;
		for (int32 Index = 2; Index < Poly.Num(); ++Index)
		{
			Sum += FVector::CrossProduct(Poly[Index - 1] - Poly[0], Poly[Index] - Poly[0]) * 0.5;
		}
		return Sum;
	}

	/** Orders points that lie on one plane into a convex polygon, dropping repeats. */
	void SortOnPlane(TArray<FVector>& Points, const FVector& N)
	{
		TArray<FVector> Unique;
		FVector Center = FVector::ZeroVector;
		for (const FVector& Point : Points)
		{
			if (!Unique.ContainsByPredicate([&Point](const FVector& Other) { return FVector::DistSquared(Point, Other) < 1.e-6; }))
			{
				Unique.Add(Point);
				Center += Point;
			}
		}
		Points.Reset();
		if (Unique.Num() < 3)
		{
			return;
		}
		Center /= Unique.Num();
		FVector U, V;
		N.FindBestAxisVectors(U, V);
		Unique.Sort([&](const FVector& A, const FVector& B)
		{
			return FMath::Atan2((A - Center) | V, (A - Center) | U) < FMath::Atan2((B - Center) | V, (B - Center) | U);
		});
		Points = MoveTemp(Unique);
	}
}

bool FAstrosolMeteorSource::Read(UStaticMesh* Mesh, FAstrosolMeteorSource& Out)
{
	const FStaticMeshRenderData* Render = Mesh ? Mesh->GetRenderData() : nullptr;
	if (!Render || Render->LODResources.Num() == 0)
	{
		return false;
	}
	const FStaticMeshLODResources& Lod = Render->LODResources[0];
	const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& Verts = Lod.VertexBuffers.StaticMeshVertexBuffer;
	const FIndexArrayView Indices = Lod.IndexBuffer.GetArrayView();
	const int32 VertNum = static_cast<int32>(Positions.GetNumVertices());
	if (VertNum < 4 || Indices.Num() < 12)
	{
		return false;
	}
	Out.Positions.SetNum(VertNum);
	Out.Normals.SetNum(VertNum);
	for (int32 Index = 0; Index < VertNum; ++Index)
	{
		Out.Positions[Index] = FVector(Positions.VertexPosition(Index));
		Out.Normals[Index] = FVector(FVector3f(Verts.VertexTangentZ(Index)));
	}
	Out.Indices.SetNum(Indices.Num());
	for (int32 Index = 0; Index < Indices.Num(); ++Index)
	{
		Out.Indices[Index] = static_cast<int32>(Indices[Index]);
	}
	return true;
}

TSharedRef<const FAstrosolMeteorShape, ESPMode::ThreadSafe> FAstrosolMeteorShape::Build(const FAstrosolMeteorSource& Source, uint64 Key, double InStep)
{
	using namespace AstrosolMeteorShapePrivate;
	const double StartTime = FPlatformTime::Seconds();
	TSharedRef<FAstrosolMeteorShape, ESPMode::ThreadSafe> Shape = MakeShared<FAstrosolMeteorShape, ESPMode::ThreadSafe>();
	Shape->Step = FMath::Max(InStep, 1.0);
	const double Step = Shape->Step;
	const int32 TriNum = Source.Indices.Num() / 3;
	auto Corner = [&Source](int32 Tri, int32 Index) -> const FVector& { return Source.Positions[Source.Indices[Tri * 3 + Index]]; };

	FBox Bounds(ForceInit);
	double Signed = 0.0;
	for (int32 Tri = 0; Tri < TriNum; ++Tri)
	{
		const FVector& A = Corner(Tri, 0);
		const FVector& B = Corner(Tri, 1);
		const FVector& C = Corner(Tri, 2);
		Bounds += A;
		Bounds += B;
		Bounds += C;
		Signed += (A | FVector::CrossProduct(B, C)) / 6.0;
	}
	Shape->Winding = Signed >= 0.0 ? 1.0 : -1.0;
	const double RockVolume = FMath::Abs(Signed);

	int32 BadTets = 0;
	Shape->Tets.Reserve(TriNum);
	for (int32 Tri = 0; Tri < TriNum; ++Tri)
	{
		const FVector P[3] = { Corner(Tri, 0), Corner(Tri, 1), Corner(Tri, 2) };
		const FVector Out = FVector::CrossProduct(P[1] - P[0], P[2] - P[0]) * Shape->Winding;
		if (Out.SizeSquared() < 1.e-8)
		{
			continue;
		}
		FTet Tet;
		Tet.Box = FBox(ForceInit);
		Tet.Box += FVector::ZeroVector;
		for (int32 Side = 0; Side < 3; ++Side)
		{
			Tet.Box += P[Side];
			FVector N = FVector::CrossProduct(P[Side], P[(Side + 1) % 3]).GetSafeNormal();
			if ((N | P[(Side + 2) % 3]) > 0.0)
			{
				N = -N;
			}
			Tet.N[Side] = N;
			Tet.D[Side] = 0.0;
		}
		Tet.N[3] = Out.GetSafeNormal();
		Tet.D[3] = Tet.N[3] | P[0];
		BadTets += Tet.D[3] <= 0.0 ? 1 : 0;
		Shape->Tets.Add(Tet);
	}

	// Seeds: a loose grid, each point pushed off its spot so the pieces come out as uneven broken rock.
	FRandomStream Random(static_cast<int32>(GetTypeHash(Key)));
	const FIntVector Grid(
		FMath::Max(1, FMath::CeilToInt32(Bounds.GetSize().X / Step)),
		FMath::Max(1, FMath::CeilToInt32(Bounds.GetSize().Y / Step)),
		FMath::Max(1, FMath::CeilToInt32(Bounds.GetSize().Z / Step)));
	const FVector GridMin = Bounds.GetCenter() - FVector(Grid) * Step * 0.5;
	TArray<FBox> TriBoxes;
	TriBoxes.Reserve(TriNum);
	for (int32 Tri = 0; Tri < TriNum; ++Tri)
	{
		FBox Box(ForceInit);
		Box += Corner(Tri, 0);
		Box += Corner(Tri, 1);
		Box += Corner(Tri, 2);
		TriBoxes.Add(Box);
	}
	TArray<FVector> Seeds;
	const double MinDepthSq = FMath::Square(Step * 0.25);
	for (int32 Z = 0; Z < Grid.Z; ++Z)
	{
		for (int32 Y = 0; Y < Grid.Y; ++Y)
		{
			for (int32 X = 0; X < Grid.X; ++X)
			{
				const double Jx = Random.FRandRange(-0.3f, 0.3f);
				const double Jy = Random.FRandRange(-0.3f, 0.3f);
				const double Jz = Random.FRandRange(-0.3f, 0.3f);
				const FVector Seed = GridMin + FVector(X + 0.5 + Jx, Y + 0.5 + Jy, Z + 0.5 + Jz) * Step;
				if (!Shape->InsideRock(Seed))
				{
					continue;
				}
				// A seed just under the skin would make a thin flake, so its space goes to its neighbours.
				bool bDeep = true;
				for (int32 Tri = 0; Tri < TriNum && bDeep; ++Tri)
				{
					if (TriBoxes[Tri].ComputeSquaredDistanceToPoint(Seed) >= MinDepthSq)
					{
						continue;
					}
					const FVector Near = FMath::ClosestPointOnTriangleToPoint(Seed, Corner(Tri, 0), Corner(Tri, 1), Corner(Tri, 2));
					bDeep = FVector::DistSquared(Near, Seed) >= MinDepthSq;
				}
				if (bDeep)
				{
					Seeds.Add(Seed);
				}
			}
		}
	}
	if (Seeds.Num() == 0)
	{
		Seeds.Add(FVector::ZeroVector);
	}

	// Cells: the space nearer to one seed than to any other.
	const int32 Num = Seeds.Num();
	Shape->Pieces.SetNum(Num);
	const FBox Room = Bounds.ExpandBy(Step * 0.5);
	TArray<FVector> Scratch;
	TArray<int32> Order;
	for (int32 Self = 0; Self < Num; ++Self)
	{
		FAstrosolMeteorPiece& Piece = Shape->Pieces[Self];
		Piece.Seed = Seeds[Self];
		// No rock lies farther than this from its nearest seed. The volume check below would report it.
		const FBox Near = Room.Overlap(FBox(Piece.Seed - FVector(Step * 3.0), Piece.Seed + FVector(Step * 3.0)));
		const FVector Lo = Near.Min;
		const FVector Hi = Near.Max;
		const TArray<FVector> Sides[6] = {
			{ FVector(Lo.X, Lo.Y, Lo.Z), FVector(Lo.X, Hi.Y, Lo.Z), FVector(Lo.X, Hi.Y, Hi.Z), FVector(Lo.X, Lo.Y, Hi.Z) },
			{ FVector(Hi.X, Lo.Y, Lo.Z), FVector(Hi.X, Hi.Y, Lo.Z), FVector(Hi.X, Hi.Y, Hi.Z), FVector(Hi.X, Lo.Y, Hi.Z) },
			{ FVector(Lo.X, Lo.Y, Lo.Z), FVector(Hi.X, Lo.Y, Lo.Z), FVector(Hi.X, Lo.Y, Hi.Z), FVector(Lo.X, Lo.Y, Hi.Z) },
			{ FVector(Lo.X, Hi.Y, Lo.Z), FVector(Hi.X, Hi.Y, Lo.Z), FVector(Hi.X, Hi.Y, Hi.Z), FVector(Lo.X, Hi.Y, Hi.Z) },
			{ FVector(Lo.X, Lo.Y, Lo.Z), FVector(Hi.X, Lo.Y, Lo.Z), FVector(Hi.X, Hi.Y, Lo.Z), FVector(Lo.X, Hi.Y, Lo.Z) },
			{ FVector(Lo.X, Lo.Y, Hi.Z), FVector(Hi.X, Lo.Y, Hi.Z), FVector(Hi.X, Hi.Y, Hi.Z), FVector(Lo.X, Hi.Y, Hi.Z) } };
		for (const TArray<FVector>& Side : Sides)
		{
			Piece.Cell.AddDefaulted_GetRef().Poly = Side;
		}

		Order.Reset();
		for (int32 Other = 0; Other < Num; ++Other)
		{
			if (Other != Self && FVector::DistSquared(Seeds[Other], Seeds[Self]) < FMath::Square(Step * 10.5))
			{
				Order.Add(Other);
			}
		}
		Order.Sort([&](int32 A, int32 B) { return FVector::DistSquared(Seeds[A], Seeds[Self]) < FVector::DistSquared(Seeds[B], Seeds[Self]); });
		for (int32 Other : Order)
		{
			double ReachSq = 0.0;
			for (const FAstrosolMeteorPiece::FCellFace& Face : Piece.Cell)
			{
				for (const FVector& Point : Face.Poly)
				{
					ReachSq = FMath::Max(ReachSq, FVector::DistSquared(Point, Seeds[Self]));
				}
			}
			if (FVector::DistSquared(Seeds[Other], Seeds[Self]) > 4.0 * ReachSq)
			{
				break;
			}
			const FVector N = (Seeds[Other] - Seeds[Self]).GetSafeNormal();
			const double D = N | ((Seeds[Other] + Seeds[Self]) * 0.5);
			bool bCut = false;
			for (const FAstrosolMeteorPiece::FCellFace& Face : Piece.Cell)
			{
				for (const FVector& Point : Face.Poly)
				{
					bCut |= (N | Point) - D > OnPlane;
				}
			}
			if (!bCut)
			{
				continue;
			}
			FAstrosolMeteorPiece::FCellFace Wall;
			Wall.Neighbor = Other;
			for (int32 Face = Piece.Cell.Num() - 1; Face >= 0; --Face)
			{
				TArray<FVector>& Poly = Piece.Cell[Face].Poly;
				ClipPoly(Poly, Scratch, N, D);
				for (const FVector& Point : Poly)
				{
					if (FMath::Abs((N | Point) - D) <= OnPlane * 4.0)
					{
						Wall.Poly.Add(Point);
					}
				}
				if (Poly.Num() < 3)
				{
					Piece.Cell.RemoveAt(Face);
				}
			}
			SortOnPlane(Wall.Poly, N);
			if (Wall.Poly.Num() >= 3)
			{
				Piece.Cell.Add(MoveTemp(Wall));
			}
		}
	}

	TMap<FIntVector, int32> BlockAt;
	for (int32 Self = 0; Self < Num; ++Self)
	{
		const FVector Cell = (Seeds[Self] - Bounds.Min) / (Step * 4.0);
		const FIntVector Spot(FMath::FloorToInt32(Cell.X), FMath::FloorToInt32(Cell.Y), FMath::FloorToInt32(Cell.Z));
		const int32* Known = BlockAt.Find(Spot);
		const int32 Block = Known ? *Known : BlockAt.Add(Spot, Shape->Blocks.AddDefaulted());
		Shape->Blocks[Block].Add(Self);
		Shape->Pieces[Self].Block = Block;
	}

	// Skin: the outer triangles, cut along the cells. Note which walls reach the surface.
	TSet<uint64> Crossed;
	auto PairKey = [](int32 A, int32 B) { return (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint32>(FMath::Max(A, B)); };
	TArray<FAstrosolMeteorVertex> Poly, PolyScratch;
	for (int32 Self = 0; Self < Num; ++Self)
	{
		FAstrosolMeteorPiece& Piece = Shape->Pieces[Self];
		FBox CellBox(ForceInit);
		for (const FAstrosolMeteorPiece::FCellFace& Face : Piece.Cell)
		{
			for (const FVector& Point : Face.Poly)
			{
				CellBox += Point;
			}
		}
		for (int32 Tri = 0; Tri < TriNum; ++Tri)
		{
			if (!CellBox.Intersect(TriBoxes[Tri]))
			{
				continue;
			}
			Poly.Reset();
			for (int32 Index = 0; Index < 3; ++Index)
			{
				Poly.Add({ Corner(Tri, Index), Source.Normals[Source.Indices[Tri * 3 + Index]] });
			}
			for (const FAstrosolMeteorPiece::FCellFace& Face : Piece.Cell)
			{
				if (Face.Neighbor != INDEX_NONE && Poly.Num() > 0)
				{
					const FVector N = (Seeds[Face.Neighbor] - Piece.Seed).GetSafeNormal();
					ClipVerts(Poly, PolyScratch, N, N | ((Seeds[Face.Neighbor] + Piece.Seed) * 0.5));
				}
			}
			if (Poly.Num() < 3)
			{
				continue;
			}
			for (const FAstrosolMeteorPiece::FCellFace& Face : Piece.Cell)
			{
				if (Face.Neighbor == INDEX_NONE)
				{
					continue;
				}
				const FVector N = (Seeds[Face.Neighbor] - Piece.Seed).GetSafeNormal();
				const double D = N | ((Seeds[Face.Neighbor] + Piece.Seed) * 0.5);
				for (const FAstrosolMeteorVertex& Vert : Poly)
				{
					if (FMath::Abs((N | Vert.P) - D) <= OnPlane * 4.0)
					{
						Crossed.Add(PairKey(Self, Face.Neighbor));
						break;
					}
				}
			}
			for (int32 Index = 2; Index < Poly.Num(); ++Index)
			{
				if (FVector::CrossProduct(Poly[Index - 1].P - Poly[0].P, Poly[Index].P - Poly[0].P).SizeSquared() > 1.e-10)
				{
					Piece.Skin.Add(Poly[0]);
					Piece.Skin.Add(Poly[Index - 1]);
					Piece.Skin.Add(Poly[Index]);
				}
			}
		}
	}

	// Walls: built once per touching pair, so both sides always match.
	for (int32 Self = 0; Self < Num; ++Self)
	{
		for (const FAstrosolMeteorPiece::FCellFace& Face : Shape->Pieces[Self].Cell)
		{
			if (Face.Neighbor <= Self)
			{
				continue;
			}
			FAstrosolMeteorWall Wall;
			Wall.A = Self;
			Wall.B = Face.Neighbor;
			Wall.Normal = (Seeds[Face.Neighbor] - Seeds[Self]).GetSafeNormal();
			if (Crossed.Contains(PairKey(Self, Face.Neighbor)))
			{
				Shape->ClipToRock(Face.Poly, Wall.Normal, Wall.Tris);
			}
			else
			{
				FVector Middle = FVector::ZeroVector;
				for (const FVector& Point : Face.Poly)
				{
					Middle += Point;
				}
				if (Shape->InsideRock(Middle / Face.Poly.Num()))
				{
					Shape->AppendFan(Face.Poly, Wall.Normal, Wall.Tris);
				}
			}
			for (int32 Index = 0; Index + 2 < Wall.Tris.Num(); Index += 3)
			{
				Wall.Area += FVector::CrossProduct(Wall.Tris[Index + 1] - Wall.Tris[Index], Wall.Tris[Index + 2] - Wall.Tris[Index]).Size() * 0.5;
			}
			if (Wall.Tris.Num() > 0)
			{
				const int32 WallIndex = Shape->Walls.Add(MoveTemp(Wall));
				Shape->Pieces[Self].Walls.Add(WallIndex);
				Shape->Pieces[Face.Neighbor].Walls.Add(WallIndex);
			}
		}
	}

	// Measure each piece, and check that it is closed.
	int32 OpenPieces = 0;
	double PieceVolume = 0.0;
	TArray<FAstrosolMeteorVertex> Closed;
	for (int32 Self = 0; Self < Num; ++Self)
	{
		FAstrosolMeteorPiece& Piece = Shape->Pieces[Self];
		Closed.Reset();
		Shape->AppendPiece(Self, Closed);
		FVector AreaSum = FVector::ZeroVector;
		FVector Moment = FVector::ZeroVector;
		double Area = 0.0;
		double Volume = 0.0;
		for (int32 Index = 0; Index + 2 < Closed.Num(); Index += 3)
		{
			const FVector A = Closed[Index].P - Piece.Seed;
			const FVector B = Closed[Index + 1].P - Piece.Seed;
			const FVector C = Closed[Index + 2].P - Piece.Seed;
			const FVector Cross = FVector::CrossProduct(B - A, C - A) * 0.5;
			AreaSum += Cross;
			Area += Cross.Size();
			const double Tet = (A | FVector::CrossProduct(B, C)) / 6.0 * Shape->Winding;
			Volume += Tet;
			Moment += (A + B + C) * (Tet * 0.25);
			Piece.Bounds += Closed[Index].P;
			Piece.Bounds += Closed[Index + 1].P;
			Piece.Bounds += Closed[Index + 2].P;
		}
		Piece.Volume = Volume;
		Piece.Centroid = Piece.Seed + (Volume > 1.e-3 ? Moment / Volume : FVector::ZeroVector);
		PieceVolume += Volume;
		if (Volume <= 1.e-3 || AreaSum.Size() > Area * 1.e-3)
		{
			++OpenPieces;
		}
	}
	if (BadTets > 0 || OpenPieces > 0 || FMath::Abs(PieceVolume - RockVolume) > RockVolume * 1.e-3)
	{
		Shape->Problem = FString::Printf(
			TEXT("%d of %d pieces are not closed, pieces hold %.4f of the rock's volume, and %d triangles face the wrong way"),
			OpenPieces, Num, RockVolume > 0.0 ? PieceVolume / RockVolume : 0.0, BadTets);
	}
	Shape->BuildMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;
	return Shape;
}

bool FAstrosolMeteorShape::InsideRock(const FVector& Point) const
{
	for (const FTet& Tet : Tets)
	{
		if (Tet.Box.IsInsideOrOn(Point)
			&& (Tet.N[0] | Point) <= 1.e-6
			&& (Tet.N[1] | Point) <= 1.e-6
			&& (Tet.N[2] | Point) <= 1.e-6
			&& (Tet.N[3] | Point) <= Tet.D[3])
		{
			return true;
		}
	}
	return false;
}

void FAstrosolMeteorShape::AppendFan(const TArray<FVector>& Poly, const FVector& Outward, TArray<FVector>& Out) const
{
	const bool bKeep = (AstrosolMeteorShapePrivate::AreaVector(Poly) | Outward) * Winding > 0.0;
	for (int32 Index = 2; Index < Poly.Num(); ++Index)
	{
		if (FVector::CrossProduct(Poly[Index - 1] - Poly[0], Poly[Index] - Poly[0]).SizeSquared() <= 1.e-10)
		{
			continue;
		}
		Out.Add(Poly[0]);
		Out.Add(bKeep ? Poly[Index - 1] : Poly[Index]);
		Out.Add(bKeep ? Poly[Index] : Poly[Index - 1]);
	}
}

void FAstrosolMeteorShape::ClipToRock(const TArray<FVector>& Poly, const FVector& Outward, TArray<FVector>& Out) const
{
	FBox Box(ForceInit);
	for (const FVector& Point : Poly)
	{
		Box += Point;
	}
	TArray<FVector> Part, Scratch;
	for (const FTet& Tet : Tets)
	{
		if (!Box.Intersect(Tet.Box))
		{
			continue;
		}
		Part = Poly;
		for (int32 Side = 0; Side < 4 && Part.Num() > 0; ++Side)
		{
			AstrosolMeteorShapePrivate::ClipPoly(Part, Scratch, Tet.N[Side], Tet.D[Side]);
		}
		if (Part.Num() >= 3)
		{
			AppendFan(Part, Outward, Out);
		}
	}
}

void FAstrosolMeteorShape::AppendPiece(int32 Piece, TArray<FAstrosolMeteorVertex>& Out) const
{
	const FAstrosolMeteorPiece& Self = Pieces[Piece];
	Out.Append(Self.Skin);
	for (int32 WallIndex : Self.Walls)
	{
		const FAstrosolMeteorWall& Wall = Walls[WallIndex];
		const bool bForward = Wall.A == Piece;
		const FVector N = bForward ? Wall.Normal : -Wall.Normal;
		for (int32 Index = 0; Index + 2 < Wall.Tris.Num(); Index += 3)
		{
			Out.Add({ Wall.Tris[Index], N });
			Out.Add({ Wall.Tris[Index + (bForward ? 1 : 2)], N });
			Out.Add({ Wall.Tris[Index + (bForward ? 2 : 1)], N });
		}
	}
}

void FAstrosolMeteorShape::BlockMesh(int32 Block, const TSet<int32>& Removed, TArray<FVector>& Positions, TArray<FVector>& Normals, TArray<int32>& Indices) const
{
	auto Add = [&](const FVector& P, const FVector& N)
	{
		Indices.Add(Positions.Add(P));
		Normals.Add(N);
	};
	for (int32 Piece : Blocks[Block])
	{
		if (Removed.Contains(Piece))
		{
			continue;
		}
		for (const FAstrosolMeteorVertex& Vert : Pieces[Piece].Skin)
		{
			Add(Vert.P, Vert.N);
		}
		for (int32 WallIndex : Pieces[Piece].Walls)
		{
			const FAstrosolMeteorWall& Wall = Walls[WallIndex];
			if (!Removed.Contains(Wall.Other(Piece)))
			{
				continue;
			}
			const bool bForward = Wall.A == Piece;
			const FVector N = bForward ? Wall.Normal : -Wall.Normal;
			for (int32 Index = 0; Index + 2 < Wall.Tris.Num(); Index += 3)
			{
				Add(Wall.Tris[Index], N);
				Add(Wall.Tris[Index + (bForward ? 1 : 2)], N);
				Add(Wall.Tris[Index + (bForward ? 2 : 1)], N);
			}
		}
	}
}

void FAstrosolMeteorShape::SplitPlane(int32 Piece, FVector& Normal, double& Distance) const
{
	const FVector Size = Pieces[Piece].Bounds.GetSize();
	Normal = Size.X >= Size.Y && Size.X >= Size.Z ? FVector::XAxisVector
		: (Size.Y >= Size.Z ? FVector::YAxisVector : FVector::ZAxisVector);
	Distance = Normal | Pieces[Piece].Centroid;
}

void FAstrosolMeteorShape::PieceMesh(int32 Piece, int32 Half, TArray<FVector>& Positions, TArray<FVector>& Normals, TArray<int32>& Indices) const
{
	TArray<FAstrosolMeteorVertex> Verts;
	AppendPiece(Piece, Verts);
	auto Add = [&](const FVector& P, const FVector& N)
	{
		Indices.Add(Positions.Add(P));
		Normals.Add(N);
	};
	if (Half == 0)
	{
		for (const FAstrosolMeteorVertex& Vert : Verts)
		{
			Add(Vert.P, Vert.N);
		}
		return;
	}

	FVector N;
	double D = 0.0;
	SplitPlane(Piece, N, D);
	if (Half == 2)
	{
		N = -N;
		D = -D;
	}
	TArray<FAstrosolMeteorVertex> Poly, Scratch;
	for (int32 Index = 0; Index + 2 < Verts.Num(); Index += 3)
	{
		Poly.Reset();
		Poly.Append(&Verts[Index], 3);
		AstrosolMeteorShapePrivate::ClipVerts(Poly, Scratch, N, D);
		for (int32 Fan = 2; Fan < Poly.Num(); ++Fan)
		{
			Add(Poly[0].P, Poly[0].N);
			Add(Poly[Fan - 1].P, Poly[Fan - 1].N);
			Add(Poly[Fan].P, Poly[Fan].N);
		}
	}

	// The new face: where the split plane passes through this piece's cell, inside the rock.
	TArray<FVector> Cut;
	for (const FAstrosolMeteorPiece::FCellFace& Face : Pieces[Piece].Cell)
	{
		for (int32 Index = 0; Index < Face.Poly.Num(); ++Index)
		{
			const FVector& A = Face.Poly[Index];
			const FVector& B = Face.Poly[(Index + 1) % Face.Poly.Num()];
			const double Da = (N | A) - D;
			const double Db = (N | B) - D;
			if ((Da <= 0.0) != (Db <= 0.0))
			{
				Cut.Add(A + (B - A) * (Da / (Da - Db)));
			}
		}
	}
	AstrosolMeteorShapePrivate::SortOnPlane(Cut, N);
	TArray<FVector> Cap;
	if (Cut.Num() >= 3)
	{
		ClipToRock(Cut, N, Cap);
	}
	for (const FVector& Point : Cap)
	{
		Add(Point, N);
	}
}

void FAstrosolMeteorShape::Hull(const TArray<FVector>& Positions, double Shrink, TArray<FVector>& Out)
{
	Out.Reset();
	if (Positions.Num() < 4)
	{
		return;
	}
	TSet<int32> Picked;
	FVector Center = FVector::ZeroVector;
	constexpr int32 Directions = 40;
	for (int32 Index = 0; Index < Directions; ++Index)
	{
		const double Z = 1.0 - 2.0 * (Index + 0.5) / Directions;
		const double Ring = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
		const double Angle = Index * 2.39996322972865332;
		const FVector Dir(Ring * FMath::Cos(Angle), Ring * FMath::Sin(Angle), Z);
		int32 Best = 0;
		double BestDot = -TNumericLimits<double>::Max();
		for (int32 Point = 0; Point < Positions.Num(); ++Point)
		{
			const double Dot = Positions[Point] | Dir;
			if (Dot > BestDot)
			{
				BestDot = Dot;
				Best = Point;
			}
		}
		if (!Picked.Contains(Best))
		{
			Picked.Add(Best);
			Out.Add(Positions[Best]);
			Center += Positions[Best];
		}
	}
	Center /= Out.Num();
	for (FVector& Point : Out)
	{
		Point = Center + (Point - Center) * Shrink;
	}
}
