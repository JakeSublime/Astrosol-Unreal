#include "AstrosolCaves.h"

#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolCaveShape.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolRockScatter.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeLock.h"
#include "Containers/BitArray.h"
#include <atomic>

namespace AstrosolCavesImpl
{
	using AstrosolCaveShape::FPiece;
	using AstrosolCaveShape::FVec;

	constexpr float TunnelStep = 7.0f;
	constexpr float RavineStep = 8.0f;
	constexpr float NodeJitter = 0.16f;
	constexpr float SurfaceReach = 110.0f;
	constexpr int32 MaxBatchBins = 8;

	struct FRng
	{
		uint32 State;
		FRng(uint32 Seed, int32 A, int32 B, int32 C, uint32 Salt)
		{
			State = AstrosolCaveShape::Mix(Seed ^ (Salt * 0x9e3779b9U));
			State = AstrosolCaveShape::Mix(State ^ static_cast<uint32>(A));
			State = AstrosolCaveShape::Mix(State ^ (static_cast<uint32>(B) * 0x85ebca6bU));
			State = AstrosolCaveShape::Mix(State ^ (static_cast<uint32>(C) * 0xc2b2ae35U));
		}
		float Next()
		{
			State += 0x9e3779b9U;
			return static_cast<float>(AstrosolCaveShape::Mix(State) >> 8) * (1.0f / 16777216.0f);
		}
		float Range(float Lo, float Hi) { return Lo + (Hi - Lo) * Next(); }
		bool Chance(float P) { return Next() < P; }
		int32 Int(int32 Lo, int32 Hi) { return FMath::Min(Hi, Lo + static_cast<int32>(Next() * static_cast<float>(Hi - Lo + 1))); }
	};

	FVec V(float X, float Y, float Z) { return FVec{ X, Y, Z }; }
	FVec Mix3(const FVec& A, const FVec& B, float T)
	{
		return V(FMath::Lerp(A.X, B.X, T), FMath::Lerp(A.Y, B.Y, T), FMath::Lerp(A.Z, B.Z, T));
	}
	float Dist2D(const FVec& A, const FVec& B) { return FMath::Sqrt(FMath::Square(A.X - B.X) + FMath::Square(A.Y - B.Y)); }
	int32 CellOf(double Value, int32 Size) { return FMath::FloorToInt32(Value / static_cast<double>(Size)); }

	struct FGroup
	{
		TArray<FPiece> Pieces;
		FVec Lo = V(1.0e9f, 1.0e9f, 1.0e9f);
		FVec Hi = V(-1.0e9f, -1.0e9f, -1.0e9f);

		void Add(FPiece& Piece)
		{
			AstrosolCaveShape::FinishBounds(Piece);
			Lo = V(FMath::Min(Lo.X, Piece.Lo.X), FMath::Min(Lo.Y, Piece.Lo.Y), FMath::Min(Lo.Z, Piece.Lo.Z));
			Hi = V(FMath::Max(Hi.X, Piece.Hi.X), FMath::Max(Hi.Y, Piece.Hi.Y), FMath::Max(Hi.Z, Piece.Hi.Z));
			Pieces.Add(Piece);
		}
	};

	bool Touches(const FVec& Lo, const FVec& Hi, const FVoxelIntBox& Box)
	{
		return Hi.X >= Box.Min.X && Lo.X <= Box.Max.X
			&& Hi.Y >= Box.Min.Y && Lo.Y <= Box.Max.Y
			&& Hi.Z >= Box.Min.Z && Lo.Z <= Box.Max.Z;
	}

	/** Base terrain around one surface site. */
	struct FGround
	{
		const FAstrosolMoonGeneratorInstance& Generator;
		FAstrosolMoonGeneratorInstance::FHeightArea Area;

		FGround(const FAstrosolMoonGeneratorInstance& InGenerator, float X, float Y, float Reach)
			: Generator(InGenerator)
		{
			Generator.GatherHeightArea(X - Reach, Y - Reach, X + Reach, Y + Reach, Area);
		}
		float Height(float X, float Y) const { return Generator.SampleHeightInArea(Area, X, Y); }
		bool Ice(float X, float Y) const { return Generator.SampleIceCoverUncached(X, Y, &Area) > 0.0f; }
	};

	struct FNode
	{
		FVec Pos;
		bool bCavern = false;
		bool bValid = false;
		float CavernWidth = 0.0f;
		float CavernHeight = 0.0f;
	};

	/** Shared shape builder for both cave layers. Immutable after binding. */
	struct FCaveWorld
	{
		FAstrosolCaveSettings S;
		const FAstrosolMoonGeneratorInstance* Generator = nullptr;
		uint32 Seed = 0;
		float MinTerrain = 0.0f;
		float MaxTerrain = 0.0f;
		float ColumnDepth = 2000.0f;
		int32 Bands = 0;
		TArray<FVector2D> ClearCenters;

		void Bind(const FAstrosolMoonGeneratorInstance& InGenerator)
		{
			if (Generator)
			{
				return;
			}
			Generator = &InGenerator;
			Seed = AstrosolCaveShape::Mix(static_cast<uint32>(InGenerator.GetSeed()) + 0x51ed27U);
			InGenerator.GetHeightLimits(MinTerrain, MaxTerrain);
			ColumnDepth = static_cast<float>(InGenerator.GetColumnDepth());
			Bands = FMath::Max(1, FMath::FloorToInt32((ColumnDepth + (MaxTerrain - MinTerrain)) / S.BandHeightM));
		}

		float Chance(float P) const { return FMath::Clamp(P * S.Density, 0.0f, 1.0f); }
		float TunnelRadius(FRng& Rng) const { return 0.5f * Rng.Range(S.TunnelWidthMin, S.TunnelWidthMax); }
		float BandTop(int32 Band) const { return MaxTerrain - S.BandHeightM * static_cast<float>(Band); }
		float DeepReach() const { return S.CellSize * (0.5f + NodeJitter) + 0.5f * S.CavernWidthMax + 24.0f; }

		bool NearClear(float X, float Y, float Radius) const
		{
			for (const FVector2D& Center : ClearCenters)
			{
				const float Limit = S.SpawnClearM + Radius;
				if (FVector2D::DistSquared(Center, FVector2D(X, Y)) < Limit * Limit)
				{
					return true;
				}
			}
			return false;
		}

		bool Blocked(const FGround& Ground, float X, float Y, float Radius) const
		{
			if (NearClear(X, Y, Radius + 2.0f))
			{
				return true;
			}
			const float R = Radius + 3.0f;
			return Ground.Ice(X, Y) || Ground.Ice(X + R, Y) || Ground.Ice(X - R, Y) || Ground.Ice(X, Y + R) || Ground.Ice(X, Y - R);
		}

		// ---- Pieces ----

		FPiece MakeTunnel(const FVec& A, const FVec& B, float R0, float R1, bool bOpen) const
		{
			FPiece P;
			P.Kind = AstrosolCaveShape::Tunnel;
			P.A = A;
			P.B = B;
			P.R0 = R0;
			P.R1 = R1;
			P.Rough = S.RoughnessM * FMath::Clamp(0.5f * (R0 + R1) / 3.0f, 0.6f, 1.2f);
			P.bOpen = bOpen ? 1 : 0;
			P.MaxLod = static_cast<unsigned char>(bOpen ? S.LargeLod : FMath::Max(S.LargeLod - 1, 0));
			return P;
		}

		void AddCavern(FRng& Rng, const FVec& Center, float Width, float Height, float FloorZ, bool bOpen, FGroup& Out) const
		{
			const int32 Lobes = Rng.Int(S.CavernLobesMin, S.CavernLobesMax);
			const float Half = Width * 0.5f;
			const bool bUneven = Rng.Chance(0.7f);
			FPiece Shared;
			Shared.Kind = AstrosolCaveShape::Cavern;
			Shared.D1 = FloorZ;
			Shared.Rough = S.RoughnessM * 1.8f;
			Shared.bOpen = bOpen ? 1 : 0;
			Shared.bUneven = bUneven ? 1 : 0;
			Shared.MaxLod = static_cast<unsigned char>(bOpen ? S.MaxLod : S.LargeLod - 1);
			if (Rng.Chance(S.PillarChance))
			{
				Shared.PillarCount = static_cast<unsigned char>(Rng.Int(1, Width > 40.0f ? AstrosolCaveShape::MaxPillars : 2));
				for (int32 I = 0; I < Shared.PillarCount; ++I)
				{
					const float Ang = Rng.Range(0.0f, UE_TWO_PI);
					const float D = Rng.Range(0.2f, 0.5f) * Half;
					Shared.Pillars[I].X = Center.X + FMath::Cos(Ang) * D;
					Shared.Pillars[I].Y = Center.Y + FMath::Sin(Ang) * D;
					Shared.Pillars[I].R = Rng.Range(1.4f, 2.6f);
				}
			}
			const float Start = Rng.Range(0.0f, UE_TWO_PI);
			for (int32 I = 0; I < Lobes; ++I)
			{
				FPiece P = Shared;
				const bool bMain = I == 0;
				const float Ang = Start + UE_TWO_PI * static_cast<float>(I) / static_cast<float>(Lobes) + Rng.Range(-0.4f, 0.4f);
				const float Off = bMain ? 0.0f : Half * Rng.Range(0.3f, 0.45f);
				const float Size = bMain ? Half * 0.72f : Half * Rng.Range(0.45f, 0.58f);
				const float Tall = bMain ? Height : Height * Rng.Range(0.6f, 0.95f);
				const float Yaw = Rng.Range(0.0f, UE_TWO_PI);
				P.R0 = Size;
				P.R1 = Size * Rng.Range(0.7f, 1.0f);
				P.D0 = Tall * 0.75f;
				P.A = V(Center.X + FMath::Cos(Ang) * Off, Center.Y + FMath::Sin(Ang) * Off, FloorZ + Tall * 0.25f);
				P.B = V(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0f);
				Out.Add(P);
			}
		}

		/** Winding tunnel that joins two points. */
		void AddLink(FRng& Rng, const FVec& A, const FVec& B, bool bFork, FGroup& Out, const FVec& LimitLo, const FVec& LimitHi) const
		{
			const float Len = FMath::Max(Dist2D(A, B), 1.0f);
			const int32 Steps = FMath::Max(2, FMath::CeilToInt32(Len / TunnelStep));
			const float Nx = -(B.Y - A.Y) / Len;
			const float Ny = (B.X - A.X) / Len;
			const float Amp1 = Len * Rng.Range(0.06f, 0.14f);
			const float Amp2 = Len * Rng.Range(0.02f, 0.05f);
			const float Ph1 = Rng.Range(0.0f, UE_TWO_PI);
			const float Ph2 = Rng.Range(0.0f, UE_TWO_PI);
			const float BaseR = TunnelRadius(Rng);
			const float PhR = Rng.Range(0.0f, UE_TWO_PI);
			const float MinR = S.TunnelWidthMin * 0.5f;
			const float MaxR = S.TunnelWidthMax * 0.5f;
			const int32 ForkAt = bFork ? Rng.Int(Steps / 3, FMath::Max(Steps / 3, (Steps * 2) / 3)) : -1;

			FVec Prev = A;
			float PrevR = BaseR;
			for (int32 I = 1; I <= Steps; ++I)
			{
				const float T = static_cast<float>(I) / static_cast<float>(Steps);
				const float Env = FMath::Sin(T * UE_PI);
				const float Side = Env * (Amp1 * FMath::Sin(Ph1 + T * 4.0f) + Amp2 * FMath::Sin(Ph2 + T * 11.0f));
				FVec Next = Mix3(A, B, T);
				Next.X += Nx * Side;
				Next.Y += Ny * Side;
				Next.Z += Env * 1.2f * FMath::Sin(Ph2 + T * 6.0f);
				const float R = FMath::Clamp(BaseR * (1.0f + 0.22f * FMath::Sin(PhR + T * 9.0f)), MinR, MaxR);
				FPiece P = MakeTunnel(Prev, Next, PrevR, R, false);
				Out.Add(P);
				if (I == ForkAt)
				{
					const float Yaw = FMath::Atan2(B.Y - A.Y, B.X - A.X) + Rng.Range(0.6f, 1.2f) * (Rng.Chance(0.5f) ? 1.0f : -1.0f);
					AddWander(Rng, Next, Yaw, Rng.Range(0.0f, 8.0f) * (Rng.Chance(0.5f) ? 1.0f : -1.0f),
						Rng.Range(S.TunnelLengthMin * 0.6f, S.TunnelLengthMin * 1.2f), R * 0.9f, Out, LimitLo, LimitHi);
				}
				Prev = Next;
				PrevR = R;
			}
		}

		/** Free-running tunnel that ends in a rounded pocket. */
		void AddWander(FRng& Rng, FVec Pos, float Yaw, float PitchDeg, float Length, float Radius, FGroup& Out, const FVec& LimitLo, const FVec& LimitHi) const
		{
			const int32 Steps = FMath::Max(2, FMath::CeilToInt32(Length / TunnelStep));
			const float Pitch = FMath::DegreesToRadians(PitchDeg);
			float Turn = Rng.Range(-0.2f, 0.2f);
			float R = FMath::Max(Radius, S.TunnelWidthMin * 0.5f);
			for (int32 I = 0; I < Steps; ++I)
			{
				Turn = FMath::Clamp(Turn + Rng.Range(-0.12f, 0.12f), -0.3f, 0.3f);
				Yaw += Turn;
				FVec Next = V(
					Pos.X + FMath::Cos(Yaw) * TunnelStep * FMath::Cos(Pitch),
					Pos.Y + FMath::Sin(Yaw) * TunnelStep * FMath::Cos(Pitch),
					Pos.Z + TunnelStep * FMath::Sin(Pitch));
				if (Next.X < LimitLo.X || Next.X > LimitHi.X || Next.Y < LimitLo.Y || Next.Y > LimitHi.Y)
				{
					break;
				}
				Next.Z = FMath::Clamp(Next.Z, LimitLo.Z, FMath::Max(LimitLo.Z, LimitHi.Z));
				const float NextR = FMath::Clamp(R + Rng.Range(-0.3f, 0.3f), S.TunnelWidthMin * 0.5f, S.TunnelWidthMax * 0.5f);
				FPiece P = MakeTunnel(Pos, Next, R, I == Steps - 1 ? NextR * 1.25f : NextR, false);
				Out.Add(P);
				Pos = Next;
				R = NextR;
			}
		}

		// ---- Deep network ----

		FNode GetNode(int32 Cx, int32 Cy, int32 Band) const
		{
			FNode Node;
			if (Band < 0 || Band >= Bands)
			{
				return Node;
			}
			FRng Rng(Seed, Cx, Cy, Band, 11U);
			const float Size = static_cast<float>(S.CellSize);
			Node.Pos.X = (Cx + 0.5f + Rng.Range(-NodeJitter, NodeJitter)) * Size;
			Node.Pos.Y = (Cy + 0.5f + Rng.Range(-NodeJitter, NodeJitter)) * Size;
			Node.bCavern = Rng.Chance(Chance(S.CavernChance));
			Node.CavernWidth = Rng.Range(S.CavernWidthMin, S.CavernWidthMax);
			Node.CavernHeight = Rng.Range(S.CavernHeightMin, S.CavernHeightMax);
			const float Top = BandTop(Band);
			Node.Pos.Z = Top - S.BandHeightM * 0.5f + Rng.Range(-0.14f, 0.14f) * S.BandHeightM;
			const float Above = Node.bCavern ? Node.CavernHeight + 3.0f : 7.0f;
			if (Node.Pos.Z + Above + S.RoofM > MinTerrain)
			{
				const float Ground = Generator->SampleHeightUncached(Node.Pos.X, Node.Pos.Y);
				const float Limit = Ground - S.RoofM - Above - 2.0f;
				if (Node.Pos.Z > Limit)
				{
					Node.Pos.Z = Limit;
					if (Node.Pos.Z < Top - S.BandHeightM - 8.0f)
					{
						return Node;
					}
				}
			}
			Node.bValid = Node.Pos.Z - 10.0f > MaxTerrain - ColumnDepth + S.BedrockClearM;
			return Node;
		}

		/** Height span that shapes owned by one band can reach. */
		void BandSpan(int32 Band, float& OutLo, float& OutHi) const
		{
			OutHi = BandTop(Band) + 60.0f;
			OutLo = BandTop(Band + 2) - 60.0f;
		}

		void BuildBand(FIntPoint Cell, int32 Band, FGroup& Out) const
		{
			const FNode Node = GetNode(Cell.X, Cell.Y, Band);
			if (!Node.bValid)
			{
				return;
			}
			FRng Rng(Seed, Cell.X, Cell.Y, Band, 23U);
			const float Size = static_cast<float>(S.CellSize);
			const float Reach = DeepReach() - 12.0f;
			const FVec LimitLo = V(Cell.X * Size - Reach, Cell.Y * Size - Reach, BandTop(Band + 2));
			const FVec LimitHi = V((Cell.X + 1) * Size + Reach, (Cell.Y + 1) * Size + Reach, BandTop(Band));

			if (Node.bCavern)
			{
				AddCavern(Rng, Node.Pos, Node.CavernWidth, Node.CavernHeight, Node.Pos.Z - 1.8f, false, Out);
			}

			int32 Links = 0;
			const FIntPoint Dirs[2] = { FIntPoint(1, 0), FIntPoint(0, 1) };
			for (const FIntPoint& Dir : Dirs)
			{
				const bool bLink = Rng.Chance(Chance(S.TunnelChance));
				const bool bSteep = Rng.Chance(S.SlopeSteepChance);
				const bool bFork = Rng.Chance(S.TunnelForkChance);
				if (!bLink)
				{
					continue;
				}
				FNode Other = GetNode(Cell.X + Dir.X, Cell.Y + Dir.Y, bSteep ? Band + 1 : Band);
				if (!Other.bValid && bSteep)
				{
					Other = GetNode(Cell.X + Dir.X, Cell.Y + Dir.Y, Band);
				}
				if (!Other.bValid)
				{
					continue;
				}
				const float Run = FMath::Max(Dist2D(Node.Pos, Other.Pos), 1.0f);
				const float Slope = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Other.Pos.Z - Node.Pos.Z) / Run));
				if (bSteep && Slope > S.SlopeSteepDeg + 5.0f)
				{
					Other = GetNode(Cell.X + Dir.X, Cell.Y + Dir.Y, Band);
					if (!Other.bValid)
					{
						continue;
					}
				}
				else if (Slope > S.SlopeSteepDeg + 10.0f)
				{
					continue;
				}
				AddLink(Rng, Node.Pos, Other.Pos, bFork, Out, LimitLo, LimitHi);
				++Links;
			}

			// Two links per node on average at full density, so this keeps about one shaft per 20 tunnels.
			if (Rng.Chance(Chance(S.ShaftChance * 2.0f * S.TunnelChance)))
			{
				const FNode Below = GetNode(Cell.X, Cell.Y, Band + 1);
				if (Below.bValid)
				{
					const float R = TunnelRadius(Rng);
					const int32 Steps = 5;
					FVec Prev = Node.Pos;
					for (int32 I = 1; I <= Steps; ++I)
					{
						FVec Next = Mix3(Node.Pos, Below.Pos, static_cast<float>(I) / Steps);
						if (I < Steps)
						{
							Next.X += Rng.Range(-2.0f, 2.0f);
							Next.Y += Rng.Range(-2.0f, 2.0f);
						}
						FPiece P = MakeTunnel(Prev, Next, R, R, false);
						P.Kind = AstrosolCaveShape::Shaft;
						Out.Add(P);
						Prev = Next;
					}
				}
			}

			if (Links == 0 && Rng.Chance(Chance(S.TunnelChance)))
			{
				const float Pitch = Rng.Chance(S.SlopeSteepChance)
					? Rng.Range(S.SlopeGentleDeg, S.SlopeSteepDeg)
					: Rng.Range(0.0f, S.SlopeGentleDeg);
				AddWander(Rng, Node.Pos, Rng.Range(0.0f, UE_TWO_PI), Rng.Chance(0.7f) ? -Pitch : Pitch,
					Rng.Range(S.TunnelLengthMin, S.TunnelLengthMax), TunnelRadius(Rng), Out, LimitLo, LimitHi);
			}

			if (Rng.Chance(Chance(S.RavineChance)))
			{
				AddRavine(Rng, nullptr, Node.Pos, false, Out);
			}
		}

		// ---- Surface ----

		bool AddRavine(FRng& Rng, const FGround* Ground, const FVec& Center, bool bOpen, FGroup& Out) const
		{
			const float HalfW = 0.5f * Rng.Range(S.RavineWidthMin, S.RavineWidthMax);
			const float Length = Rng.Range(S.RavineLengthMin, S.RavineLengthMax);
			float Depth = Rng.Range(S.RavineDepthMin, S.RavineDepthMax);
			if (bOpen)
			{
				Depth = FMath::Min(Depth, S.OpeningMaxDepthM);
			}
			const float Yaw = Rng.Range(0.0f, UE_TWO_PI);
			const float Bend = Rng.Range(0.5f, 1.3f) * (Rng.Chance(0.5f) ? 1.0f : -1.0f);
			const float Wiggle = Rng.Range(0.0f, UE_TWO_PI);
			const int32 Steps = FMath::Max(4, FMath::CeilToInt32(Length / RavineStep));

			TArray<FVec, TInlineAllocator<32>> Path;
			FVec Pos = V(0, 0, 0);
			FVec Mean = Pos;
			Path.Add(Pos);
			for (int32 I = 1; I <= Steps; ++I)
			{
				const float T = static_cast<float>(I) / Steps;
				const float Heading = Yaw + Bend * (T - 0.5f) + 0.25f * FMath::Sin(Wiggle + T * 9.0f);
				Pos.X += FMath::Cos(Heading) * (Length / Steps);
				Pos.Y += FMath::Sin(Heading) * (Length / Steps);
				Path.Add(Pos);
				Mean.X += Pos.X;
				Mean.Y += Pos.Y;
			}
			for (FVec& Pt : Path)
			{
				Pt.X += Center.X - Mean.X / Path.Num();
				Pt.Y += Center.Y - Mean.Y / Path.Num();
				Pt.Z = Ground ? Ground->Height(Pt.X, Pt.Y) : Center.Z + Depth * 0.5f;
				if (Ground && Blocked(*Ground, Pt.X, Pt.Y, HalfW))
				{
					return false;
				}
			}
			// Smooth the rim so small craters do not kink the floor.
			TArray<float, TInlineAllocator<32>> Smooth;
			for (int32 I = 0; I <= Steps; ++I)
			{
				float Sum = 0.0f;
				for (int32 K = -2; K <= 2; ++K)
				{
					Sum += Path[FMath::Clamp(I + K, 0, Steps)].Z;
				}
				Smooth.Add(Sum / 5.0f);
			}

			auto Taper = [Steps](int32 I)
			{
				const float T = static_cast<float>(I) / Steps;
				return AstrosolCaveShape::Smooth01(FMath::Min(T, 1.0f - T) / 0.28f);
			};
			for (int32 I = 0; I < Steps; ++I)
			{
				FPiece P;
				P.Kind = AstrosolCaveShape::Ravine;
				P.A = V(Path[I].X, Path[I].Y, Smooth[I]);
				P.B = V(Path[I + 1].X, Path[I + 1].Y, Smooth[I + 1]);
				const float T0 = Taper(I), T1 = Taper(I + 1);
				P.R0 = FMath::Max(HalfW * T0, 0.4f);
				P.R1 = FMath::Max(HalfW * T1, 0.4f);
				P.D0 = FMath::Max(Depth * FMath::Lerp(0.15f, 1.0f, T0), 1.0f);
				P.D1 = FMath::Max(Depth * FMath::Lerp(0.15f, 1.0f, T1), 1.0f);
				P.Rough = S.RoughnessM * 1.3f * FMath::Max(T0, T1);
				P.bOpen = bOpen ? 1 : 0;
				P.MaxLod = static_cast<unsigned char>(bOpen ? (HalfW >= 3.5f ? S.MaxLod : S.LargeLod) : FMath::Max(S.LargeLod - 1, 0));
				Out.Add(P);
			}
			return true;
		}

		/** Links the end of an entrance tunnel into the deep network when a node is close. */
		void JoinNetwork(FRng& Rng, const FVec& From, FGroup& Out, const FVec& LimitLo, const FVec& LimitHi) const
		{
			const int32 Cx = CellOf(From.X, S.CellSize);
			const int32 Cy = CellOf(From.Y, S.CellSize);
			const int32 Band = FMath::Max(0, FMath::FloorToInt32((MaxTerrain - From.Z) / S.BandHeightM));
			for (int32 B = Band; B <= Band + 1; ++B)
			{
				const FNode Node = GetNode(Cx, Cy, B);
				if (!Node.bValid)
				{
					continue;
				}
				const float Run = Dist2D(From, Node.Pos);
				if (Run < 8.0f || Run > 80.0f || FMath::Abs(Node.Pos.Z - From.Z) > Run * 0.7f)
				{
					continue;
				}
				if (Node.Pos.X < LimitLo.X || Node.Pos.X > LimitHi.X || Node.Pos.Y < LimitLo.Y || Node.Pos.Y > LimitHi.Y)
				{
					continue;
				}
				AddLink(Rng, From, Node.Pos, false, Out, LimitLo, LimitHi);
				return;
			}
		}

		bool AddMouth(FRng& Rng, const FGround& Ground, FVec Pos, FGroup& Out, const FVec& LimitLo, const FVec& LimitHi) const
		{
			float R = FMath::Max(TunnelRadius(Rng), 2.5f);
			if (Blocked(Ground, Pos.X, Pos.Y, R))
			{
				return false;
			}
			const float Length = FMath::Min(Rng.Range(S.TunnelLengthMin, S.TunnelLengthMax), 110.0f);
			// Head uphill when there is a slope, so the mouth opens in a wall.
			float Yaw = Rng.Range(0.0f, UE_TWO_PI);
			float Best = Ground.Height(Pos.X + 12.0f * FMath::Cos(Yaw), Pos.Y + 12.0f * FMath::Sin(Yaw)) + 3.0f;
			for (int32 I = 1; I < 6; ++I)
			{
				const float Try = Yaw + I * (UE_TWO_PI / 6.0f);
				const float H = Ground.Height(Pos.X + 12.0f * FMath::Cos(Try), Pos.Y + 12.0f * FMath::Sin(Try));
				if (H > Best)
				{
					Best = H;
					Yaw = Try;
				}
			}
			const float StartZ = Pos.Z;
			Pos.Z = StartZ + 0.3f;
			const float RampSlope = FMath::Tan(FMath::DegreesToRadians(Rng.Range(20.0f, 30.0f)));
			const float GentleSlope = FMath::Tan(FMath::DegreesToRadians(Rng.Range(2.0f, S.SlopeGentleDeg * 0.8f)));
			const int32 Steps = FMath::Max(4, FMath::CeilToInt32(Length / TunnelStep));
			const int32 ForkAt = Rng.Chance(S.TunnelForkChance) ? (Steps * 2) / 3 : -1;
			float Turn = Rng.Range(-0.15f, 0.15f);
			bool bOpen = true;
			float Cover = 0.0f;
			for (int32 I = 0; I < Steps; ++I)
			{
				Turn = FMath::Clamp(Turn + Rng.Range(-0.1f, 0.1f), -0.25f, 0.25f);
				Yaw += I < 2 ? 0.0f : Turn;
				FVec Next = V(Pos.X + FMath::Cos(Yaw) * TunnelStep, Pos.Y + FMath::Sin(Yaw) * TunnelStep, Pos.Z);
				if (Next.X < LimitLo.X || Next.X > LimitHi.X || Next.Y < LimitLo.Y || Next.Y > LimitHi.Y)
				{
					break;
				}
				const float G = Ground.Height(Next.X, Next.Y);
				const bool bShallow = G - Pos.Z < R + S.RoofM + 4.0f;
				Next.Z = Pos.Z - TunnelStep * (bShallow ? RampSlope : GentleSlope);
				Next.Z = FMath::Max(Next.Z, FMath::Min(Pos.Z, G - S.OpeningMaxDepthM));
				Cover = G - Next.Z - R;
				if (bOpen && Blocked(Ground, Next.X, Next.Y, R))
				{
					return false;
				}
				const float NextR = FMath::Clamp(R + Rng.Range(-0.3f, 0.3f), S.TunnelWidthMin * 0.5f, S.TunnelWidthMax * 0.5f);
				FPiece P = MakeTunnel(Pos, Next, R, NextR, bOpen);
				Out.Add(P);
				if (bOpen && Cover > S.RoofM + 2.0f)
				{
					bOpen = false;
				}
				Pos = Next;
				R = NextR;
				if (I == ForkAt && !bOpen)
				{
					AddWander(Rng, Pos, Yaw + (Rng.Chance(0.5f) ? 0.9f : -0.9f), -6.0f, 35.0f, R * 0.9f, Out, LimitLo, LimitHi);
				}
			}
			if (bOpen)
			{
				return false;
			}
			JoinNetwork(Rng, Pos, Out, LimitLo, LimitHi);
			return true;
		}

		bool AddOpenCavern(FRng& Rng, const FGround& Ground, const FVec& Pos, FGroup& Out, const FVec& LimitLo, const FVec& LimitHi) const
		{
			const float Width = Rng.Range(S.CavernWidthMin, FMath::Max(S.CavernWidthMin, FMath::Min(S.CavernWidthMax, 48.0f)));
			const float Height = Rng.Range(FMath::Max(S.CavernHeightMin, S.CavernHeightMax * 0.6f), S.CavernHeightMax);
			const float Half = Width * 0.5f;
			float Low = Pos.Z;
			for (int32 I = 0; I < 6; ++I)
			{
				const float Ang = I * (UE_TWO_PI / 6.0f);
				const float X = Pos.X + FMath::Cos(Ang) * Half * 0.8f;
				const float Y = Pos.Y + FMath::Sin(Ang) * Half * 0.8f;
				Low = FMath::Min(Low, Ground.Height(X, Y));
				if (Ground.Ice(X, Y))
				{
					return false;
				}
			}
			if (Pos.Z - Low > 10.0f || Blocked(Ground, Pos.X, Pos.Y, Half))
			{
				return false;
			}
			// The crown of the main lobe breaks through, leaving a collapsed skylight.
			const float FloorZ = Pos.Z - Height * 0.72f;
			AddCavern(Rng, Pos, Width, Height, FloorZ, true, Out);
			const float Yaw = Rng.Range(0.0f, UE_TWO_PI);
			const FVec Exit = V(Pos.X + FMath::Cos(Yaw) * Half * 0.4f, Pos.Y + FMath::Sin(Yaw) * Half * 0.4f, FloorZ + 1.8f);
			const int32 Before = Out.Pieces.Num();
			AddWander(Rng, Exit, Yaw, -14.0f, 45.0f, TunnelRadius(Rng), Out, LimitLo, LimitHi);
			if (Out.Pieces.Num() > Before)
			{
				const FVec End = Out.Pieces.Last().B;
				JoinNetwork(Rng, End, Out, LimitLo, LimitHi);
			}
			return true;
		}

		void BuildSurface(FIntPoint Cell, FGroup& Out) const
		{
			FRng Rng(Seed, Cell.X, Cell.Y, 0, 37U);
			const float Size = static_cast<float>(S.OpeningCellSize);
			const float Expected = FMath::Square(Size / S.OpeningSpacingM) * S.Density;
			int32 Count = FMath::FloorToInt32(Expected);
			Count += Rng.Chance(Expected - Count) ? 1 : 0;
			Count = FMath::Min(Count, 4);
			const float Reach = SurfaceReach - 30.0f;
			const FVec LimitLo = V(Cell.X * Size - Reach, Cell.Y * Size - Reach, MinTerrain - 200.0f);
			const FVec LimitHi = V((Cell.X + 1) * Size + Reach, (Cell.Y + 1) * Size + Reach, MaxTerrain);

			for (int32 N = 0; N < Count; ++N)
			{
				const float Pick = Rng.Next();
				for (int32 Try = 0; Try < 4; ++Try)
				{
					FVec Pos = V((Cell.X + Rng.Range(0.15f, 0.85f)) * Size, (Cell.Y + Rng.Range(0.15f, 0.85f)) * Size, 0.0f);
					if (NearClear(Pos.X, Pos.Y, 6.0f))
					{
						continue;
					}
					const FGround Ground(*Generator, Pos.X, Pos.Y, 130.0f);
					Pos.Z = Ground.Height(Pos.X, Pos.Y);
					FGroup Site;
					bool bMade;
					if (Pick < S.RavineOpenChance)
					{
						bMade = AddRavine(Rng, &Ground, Pos, true, Site);
					}
					else if (Pick < S.RavineOpenChance + S.CavernOpenChance)
					{
						bMade = AddOpenCavern(Rng, Ground, Pos, Site, LimitLo, LimitHi);
					}
					else
					{
						bMade = AddMouth(Rng, Ground, Pos, Site, LimitLo, LimitHi);
					}
					if (bMade)
					{
						for (FPiece& P : Site.Pieces)
						{
							Out.Add(P);
						}
						break;
					}
				}
			}
		}

		/** Applies the per-column roof and bedrock limits. Depth is meters below the base surface. */
		float Limit(const FPiece& P, float Dist, float Depth) const
		{
			Dist = FMath::Max(Dist, Depth - (ColumnDepth - S.BedrockClearM));
			if (!P.bOpen)
			{
				Dist = FMath::Max(Dist, S.RoofM - Depth);
			}
			return Dist;
		}
	};

	// ---- Sampling ----

	class FCaveBatch : public IAstrosolShapeBatch
	{
	public:
		const FCaveWorld* World = nullptr;
		bool bDetail = true;
		TArray<FAstrosolWorldFeatureCellRef> Keep;
		float MinX = 0.0f, MinY = 0.0f, BinSize = 1.0f;
		int32 Bins = 1;
		float MinZ = 1.0e9f, MaxZ = -1.0e9f;
		TArray<TArray<const FPiece*>> Grid;

		void Setup(const FCaveWorld& InWorld, const FVoxelIntBox& Box, int32 LOD)
		{
			World = &InWorld;
			bDetail = LOD < InWorld.S.LargeLod;
			const float Span = static_cast<float>(FMath::Max3(Box.Max.X - Box.Min.X, Box.Max.Y - Box.Min.Y, 1));
			Bins = FMath::Clamp(FMath::CeilToInt32(Span / 8.0f), 1, MaxBatchBins);
			BinSize = Span / Bins;
			MinX = static_cast<float>(Box.Min.X);
			MinY = static_cast<float>(Box.Min.Y);
			Grid.SetNum(Bins * Bins);
		}

		int32 Bin(float Value, float Origin) const
		{
			return FMath::Clamp(FMath::FloorToInt32((Value - Origin) / BinSize), 0, Bins - 1);
		}

		void Add(const FPiece& P)
		{
			MinZ = FMath::Min(MinZ, P.Lo.Z);
			MaxZ = FMath::Max(MaxZ, P.Hi.Z);
			const int32 X0 = Bin(P.Lo.X, MinX), X1 = Bin(P.Hi.X, MinX);
			const int32 Y0 = Bin(P.Lo.Y, MinY), Y1 = Bin(P.Hi.Y, MinY);
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					Grid[Y * Bins + X].Add(&P);
				}
			}
		}

		virtual float ApplyDensity(const FVector& Position, float Density) const override
		{
			const float Z = static_cast<float>(Position.Z);
			if (Z < MinZ || Z > MaxZ || Density > 0.6f)
			{
				return Density;
			}
			const float X = static_cast<float>(Position.X);
			const float Y = static_cast<float>(Position.Y);
			const float Depth = -Density * 5.0f;
			float Best = AstrosolCaveShape::Far;
			for (const FPiece* P : Grid[Bin(Y, MinY) * Bins + Bin(X, MinX)])
			{
				const float D = AstrosolCaveShape::Distance(*P, X, Y, Z, World->Seed, bDetail);
				if (D < Best)
				{
					Best = FMath::Min(Best, World->Limit(*P, D, Depth));
				}
			}
			return Best < 5.0f ? FMath::Max(Density, -Best / 5.0f) : Density;
		}
	};

	bool GatherGroup(const FCaveWorld& World, const FGroup& Group, const FAstrosolWorldFeatureCellRef& Cell,
		const FVoxelIntBox& Box, int32 LOD, bool bAnyOnly, FAstrosolTerrainShapers& Out)
	{
		if (Group.Pieces.Num() == 0 || !Touches(Group.Lo, Group.Hi, Box))
		{
			return false;
		}
		FCaveBatch* Batch = nullptr;
		for (const FPiece& P : Group.Pieces)
		{
			if (LOD > P.MaxLod || !Touches(P.Lo, P.Hi, Box))
			{
				continue;
			}
			if (bAnyOnly)
			{
				return true;
			}
			if (!Batch)
			{
				if (!Out.Batch.IsValid())
				{
					TSharedRef<FCaveBatch, ESPMode::ThreadSafe> Made = MakeShared<FCaveBatch, ESPMode::ThreadSafe>();
					Made->Setup(World, Box, LOD);
					Out.Batch = Made;
				}
				Batch = static_cast<FCaveBatch*>(Out.Batch.Get());
				Batch->Keep.Add(Cell);
			}
			Batch->Add(P);
		}
		return Batch != nullptr;
	}

	// ---- Layers ----

	class FCaveLayerBase : public IAstrosolWorldFeatureLayer
	{
	public:
		explicit FCaveLayerBase(const TSharedRef<FCaveWorld, ESPMode::ThreadSafe>& InWorld) : World(InWorld) {}

		virtual void BuildCell(const IAstrosolWorldTerrain&, FIntPoint, TArray<FAstrosolWorldFeature>&) const override {}
		virtual bool ShapesTerrain() const override { return true; }
		virtual bool ShapesMaterial() const override { return false; }
		virtual bool UsesShapeData() const override { return true; }
		virtual void BindLayout(const FAstrosolWorldLayout& InLayout, int32 InIndex, const FAstrosolMoonGeneratorInstance& Generator) override
		{
			Layout = &InLayout;
			Index = InIndex;
			FAstrosolWorldFeature Landing;
			if (!World->Generator && InLayout.FindDropPodLanding(Landing))
			{
				World->ClearCenters.Add(FVector2D(Landing.VoxelLocation.X, Landing.VoxelLocation.Y));
			}
			World->Bind(Generator);
		}

	protected:
		TSharedRef<FCaveWorld, ESPMode::ThreadSafe> World;
		const FAstrosolWorldLayout* Layout = nullptr;
		int32 Index = INDEX_NONE;
	};

	struct FDeepCell : FAstrosolShapeData
	{
		FIntPoint Cell;
		mutable FCriticalSection Lock;
		mutable TArray<TUniquePtr<FGroup>> Bands;
		TUniquePtr<std::atomic<FGroup*>[]> Ready;

		FDeepCell(FIntPoint InCell, int32 Count) : Cell(InCell)
		{
			Bands.SetNum(Count);
			Ready = MakeUnique<std::atomic<FGroup*>[]>(Count);
		}
	};

	class FDeepLayer : public FCaveLayerBase
	{
	public:
		using FCaveLayerBase::FCaveLayerBase;
		virtual FName GetName() const override { return AstrosolCaves::NetworkLayerName(); }
		virtual int32 GetCellSize() const override { return World->S.CellSize; }
		virtual int32 GetMaxPrepareLOD() const override { return World->S.LargeLod - 1; }
		virtual bool SkipShapeAtLod(int32 LOD) const override { return LOD >= World->S.LargeLod; }
		virtual float GetViewRange() const override { return 400.0f; }
		virtual float GetOverhang() const override { return World->DeepReach(); }
		virtual void GetHeightBand(float TerrainMinZ, float TerrainMaxZ, float& OutMinZ, float& OutMaxZ) const override
		{
			OutMinZ = TerrainMaxZ - World->ColumnDepth;
			OutMaxZ = TerrainMaxZ;
		}
		virtual TSharedPtr<const FAstrosolShapeData, ESPMode::ThreadSafe> BuildShapeData(FIntPoint Cell) const override
		{
			return MakeShared<FDeepCell, ESPMode::ThreadSafe>(Cell, World->Bands);
		}
		virtual bool GatherShapeData(const FAstrosolWorldFeatureCellRef& Cell, const FVoxelIntBox& Box, int32 LOD, bool bAnyOnly, FAstrosolTerrainShapers& Out) const override
		{
			const FDeepCell* Data = static_cast<const FDeepCell*>(Cell->ShapeData.Get());
			if (!Data)
			{
				return false;
			}
			const float H = World->S.BandHeightM;
			const int32 First = FMath::Max(0, FMath::FloorToInt32((World->MaxTerrain - Box.Max.Z - 60.0f) / H) - 2);
			const int32 Last = FMath::Min(World->Bands - 1, FMath::FloorToInt32((World->MaxTerrain - Box.Min.Z + 60.0f) / H));
			bool bAny = false;
			for (int32 Band = First; Band <= Last; ++Band)
			{
				float Lo, Hi;
				World->BandSpan(Band, Lo, Hi);
				if (Hi < Box.Min.Z || Lo > Box.Max.Z)
				{
					continue;
				}
				FGroup* Group = Data->Ready[Band].load(std::memory_order_acquire);
				if (!Group)
				{
					// Bands fill on first use, so depths nobody visits cost nothing.
					TUniquePtr<FGroup> Built = MakeUnique<FGroup>();
					World->BuildBand(Data->Cell, Band, *Built);
					FScopeLock Guard(&Data->Lock);
					if (!Data->Bands[Band].IsValid())
					{
						Data->Bands[Band] = MoveTemp(Built);
						Data->Ready[Band].store(Data->Bands[Band].Get(), std::memory_order_release);
					}
					Group = Data->Bands[Band].Get();
				}
				if (GatherGroup(*World, *Group, Cell, Box, LOD, bAnyOnly, Out))
				{
					if (bAnyOnly)
					{
						return true;
					}
					bAny = true;
				}
			}
			return bAny;
		}
	};

	struct FSurfaceCell : FAstrosolShapeData
	{
		FGroup Group;
	};

	float PieceWidth(const FPiece& P)
	{
		return P.Kind == AstrosolCaveShape::Cavern ? 2.0f * P.R0 : P.R0 + P.R1;
	}

	float PieceFloor(const FPiece& P)
	{
		switch (P.Kind)
		{
		case AstrosolCaveShape::Cavern: return P.D1;
		case AstrosolCaveShape::Ravine: return FMath::Min(P.A.Z - P.D0, P.B.Z - P.D1);
		default: return FMath::Min(P.A.Z, P.B.Z) - P.R0 * AstrosolCaveShape::TunnelFloor;
		}
	}

	/** Horizontal distance from a point to the rim of an opening. Negative inside. */
	float RimDistance(const FPiece& P, float X, float Y)
	{
		if (P.Kind == AstrosolCaveShape::Cavern)
		{
			const float Wx = X - P.A.X, Wy = Y - P.A.Y;
			const float Lx = (Wx * P.B.X + Wy * P.B.Y) / P.R0;
			const float Ly = (-Wx * P.B.Y + Wy * P.B.X) / P.R1;
			return (FMath::Sqrt(Lx * Lx + Ly * Ly) - 1.0f) * 0.5f * (P.R0 + P.R1);
		}
		const float T = AstrosolCaveShape::SegmentT(X, Y, P.A.X, P.A.Y, P.B.X, P.B.Y);
		const float Dx = X - FMath::Lerp(P.A.X, P.B.X, T);
		const float Dy = Y - FMath::Lerp(P.A.Y, P.B.Y, T);
		return FMath::Sqrt(Dx * Dx + Dy * Dy) - FMath::Lerp(P.R0, P.R1, T);
	}

	class FSurfaceLayer : public FCaveLayerBase, public IAstrosolCaveOpenings
	{
	public:
		using FCaveLayerBase::FCaveLayerBase;
		virtual FName GetName() const override { return AstrosolCaves::SurfaceLayerName(); }
		virtual int32 GetCellSize() const override { return World->S.OpeningCellSize; }
		virtual int32 GetMaxPrepareLOD() const override { return World->S.MaxLod; }
		virtual bool SkipShapeAtLod(int32 LOD) const override { return LOD > World->S.MaxLod; }
		virtual float GetViewRange() const override { return 700.0f; }
		virtual float GetOverhang() const override { return SurfaceReach; }
		virtual const IAstrosolCaveOpenings* AsCaveOpenings() const override { return this; }
		virtual void GetHeightBand(float TerrainMinZ, float TerrainMaxZ, float& OutMinZ, float& OutMaxZ) const override
		{
			OutMinZ = TerrainMinZ - 260.0f;
			OutMaxZ = TerrainMaxZ + AstrosolCaveShape::RavineSky;
		}
		virtual TSharedPtr<const FAstrosolShapeData, ESPMode::ThreadSafe> BuildShapeData(FIntPoint Cell) const override
		{
			TSharedRef<FSurfaceCell, ESPMode::ThreadSafe> Data = MakeShared<FSurfaceCell, ESPMode::ThreadSafe>();
			World->BuildSurface(Cell, Data->Group);
			return Data;
		}
		virtual bool GatherShapeData(const FAstrosolWorldFeatureCellRef& Cell, const FVoxelIntBox& Box, int32 LOD, bool bAnyOnly, FAstrosolTerrainShapers& Out) const override
		{
			const FSurfaceCell* Data = static_cast<const FSurfaceCell*>(Cell->ShapeData.Get());
			return Data && GatherGroup(*World, Data->Group, Cell, Box, LOD, bAnyOnly, Out);
		}

		virtual bool IsNearOpening(double X, double Y, float Margin) const override
		{
			const float Fx = static_cast<float>(X), Fy = static_cast<float>(Y);
			const float Pad = Margin + 4.0f;
			bool bHit = false;
			ForEachCell(X - Pad, Y - Pad, X + Pad, Y + Pad, true, [&](const FAstrosolWorldFeatureCellRef& Cell, const FGroup& Group)
			{
				if (bHit)
				{
					return;
				}
				for (const FPiece& P : Group.Pieces)
				{
					if (P.bOpen && Fx > P.Lo.X - Pad && Fx < P.Hi.X + Pad && Fy > P.Lo.Y - Pad && Fy < P.Hi.Y + Pad
						&& RimDistance(P, Fx, Fy) < Margin + P.Rough)
					{
						bHit = true;
						return;
					}
				}
			});
			return bHit;
		}

		virtual void LowerHeights(double MinX, double MinY, double Step, int32 CountX, int32 CountY, float MinWidth, float* InOutHeights) const override
		{
			if (!InOutHeights || CountX <= 0 || CountY <= 0 || Step <= 0.0)
			{
				AstrosolLogFailure(TEXT("AstrosolCaves LowerHeights"), TEXT("FSurfaceLayer::LowerHeights"), TEXT("Height grid arguments were invalid"));
				return;
			}
			if (MinWidth > World->S.CavernWidthMax)
			{
				return;
			}
			const double MaxX = MinX + Step * (CountX - 1);
			const double MaxY = MinY + Step * (CountY - 1);
			TArray<FAstrosolWorldFeatureCellRef> Keep;
			TArray<const FPiece*> Open;
			ForEachCell(MinX, MinY, MaxX, MaxY, true, [&](const FAstrosolWorldFeatureCellRef& Cell, const FGroup& Group)
			{
				bool bKept = false;
				for (const FPiece& P : Group.Pieces)
				{
					if (!P.bOpen || PieceWidth(P) < MinWidth || P.Hi.X < MinX || P.Lo.X > MaxX || P.Hi.Y < MinY || P.Lo.Y > MaxY)
					{
						continue;
					}
					if (!bKept)
					{
						Keep.Add(Cell);
						bKept = true;
					}
					Open.Add(&P);
				}
			});
			if (Open.Num() == 0)
			{
				return;
			}

			TArray<const FPiece*> Here;
			TBitArray<> Done(false, CountX * CountY);
			for (const FPiece* Seed : Open)
			{
				const int32 X0 = FMath::Max(0, FMath::CeilToInt32((Seed->Lo.X - MinX) / Step));
				const int32 X1 = FMath::Min(CountX - 1, FMath::FloorToInt32((Seed->Hi.X - MinX) / Step));
				const int32 Y0 = FMath::Max(0, FMath::CeilToInt32((Seed->Lo.Y - MinY) / Step));
				const int32 Y1 = FMath::Min(CountY - 1, FMath::FloorToInt32((Seed->Hi.Y - MinY) / Step));
				for (int32 Iy = Y0; Iy <= Y1; ++Iy)
				{
					for (int32 Ix = X0; Ix <= X1; ++Ix)
					{
						const int32 I = Iy * CountX + Ix;
						if (Done[I])
						{
							continue;
						}
						Done[I] = true;
						const float X = static_cast<float>(MinX + Step * Ix);
						const float Y = static_cast<float>(MinY + Step * Iy);
						Here.Reset();
						for (const FPiece* P : Open)
						{
							if (X >= P->Lo.X && X <= P->Hi.X && Y >= P->Lo.Y && Y <= P->Hi.Y)
							{
								Here.Add(P);
							}
						}
						InOutHeights[I] = WalkDown(Here, X, Y, InOutHeights[I]);
					}
				}
			}
		}

		virtual bool FindOpeningFloor(double MinX, double MinY, double MaxX, double MaxY, float& OutFloorZ, bool& OutReady) const override
		{
			OutFloorZ = TNumericLimits<float>::Max();
			bool bAny = false;
			OutReady = ForEachCell(MinX, MinY, MaxX, MaxY, false, [&](const FAstrosolWorldFeatureCellRef&, const FGroup& Group)
			{
				for (const FPiece& P : Group.Pieces)
				{
					if (P.bOpen && P.Hi.X >= MinX && P.Lo.X <= MaxX && P.Hi.Y >= MinY && P.Lo.Y <= MaxY)
					{
						OutFloorZ = FMath::Min(OutFloorZ, PieceFloor(P));
						bAny = true;
					}
				}
			});
			return bAny;
		}

		virtual void PrepareOpenings(double MinX, double MinY, double MaxX, double MaxY) const override
		{
			ForEachCell(MinX, MinY, MaxX, MaxY, true, [](const FAstrosolWorldFeatureCellRef&, const FGroup&) {});
		}

	private:
		/** Follows cave air down from the surface. Returns the floor, or Surface when the ground is intact. */
		float WalkDown(const TArray<const FPiece*>& Here, float X, float Y, float Surface) const
		{
			auto Dist = [&](float Z)
			{
				float Best = AstrosolCaveShape::Far;
				for (const FPiece* P : Here)
				{
					Best = FMath::Min(Best, AstrosolCaveShape::Distance(*P, X, Y, Z, World->Seed, true));
				}
				return Best;
			};
			float Z = Surface - 0.5f;
			float D = Dist(Z);
			if (D >= 0.0f)
			{
				return Surface;
			}
			const float Stop = Surface - World->S.OpeningMaxDepthM - 20.0f;
			while (Z > Stop)
			{
				const float NextZ = Z - FMath::Clamp(-D, 0.5f, 4.0f);
				const float NextD = Dist(NextZ);
				if (NextD >= 0.0f)
				{
					return FMath::Lerp(Z, NextZ, FMath::Clamp(-D / FMath::Max(NextD - D, 1.0e-3f), 0.0f, 1.0f));
				}
				Z = NextZ;
				D = NextD;
			}
			return Z;
		}

		template <typename FVisit>
		bool ForEachCell(double MinX, double MinY, double MaxX, double MaxY, bool bBuild, FVisit&& Visit) const
		{
			if (!Layout)
			{
				return true;
			}
			const int32 Size = GetCellSize();
			const int32 X0 = CellOf(MinX - SurfaceReach, Size), X1 = CellOf(MaxX + SurfaceReach, Size);
			const int32 Y0 = CellOf(MinY - SurfaceReach, Size), Y1 = CellOf(MaxY + SurfaceReach, Size);
			bool bAll = true;
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					FAstrosolWorldFeatureCellPtr Cell;
					if (bBuild)
					{
						Cell = Layout->GetCell(Index, FIntPoint(X, Y));
					}
					else
					{
						Cell = Layout->FindCell(Index, FIntPoint(X, Y));
					}
					if (!Cell.IsValid())
					{
						bAll = false;
						continue;
					}
					const FSurfaceCell* Data = static_cast<const FSurfaceCell*>(Cell->ShapeData.Get());
					if (Data && Data->Group.Pieces.Num() > 0
						&& Data->Group.Hi.X >= MinX && Data->Group.Lo.X <= MaxX
						&& Data->Group.Hi.Y >= MinY && Data->Group.Lo.Y <= MaxY)
					{
						Visit(Cell.ToSharedRef(), Data->Group);
					}
				}
			}
			return bAll;
		}
	};
}

FAstrosolCaveSettings FAstrosolCaveSettings::Load()
{
	FAstrosolCaveSettings S;
	auto F = [](const TCHAR* Key, float& Value, float Lo, float Hi)
	{
		Value = FMath::Clamp(AstrosolGameConfig::GetFloat(Key, Value), Lo, Hi);
	};
	auto I = [](const TCHAR* Key, int32& Value, int32 Lo, int32 Hi)
	{
		Value = FMath::Clamp(AstrosolGameConfig::GetInt(Key, Value), Lo, Hi);
	};
	S.bEnabled = AstrosolGameConfig::GetInt(TEXT("caves_enabled"), 1) != 0;
	F(TEXT("cave_density"), S.Density, 0.0f, 3.0f);
	F(TEXT("cave_roof"), S.RoofM, 2.0f, 30.0f);
	F(TEXT("cave_bedrock_clear"), S.BedrockClearM, 2.0f, 50.0f);
	I(TEXT("cave_cell"), S.CellSize, 64, 160);
	I(TEXT("cave_opening_cell"), S.OpeningCellSize, 96, 256);
	F(TEXT("cave_band_height"), S.BandHeightM, 40.0f, 128.0f);
	F(TEXT("cave_spawn_clear"), S.SpawnClearM, 0.0f, 200.0f);
	F(TEXT("cave_opening_max_depth"), S.OpeningMaxDepthM, 10.0f, 64.0f);
	F(TEXT("cave_roughness"), S.RoughnessM, 0.0f, 1.5f);
	I(TEXT("cave_large_lod"), S.LargeLod, 1, 4);
	I(TEXT("cave_max_lod"), S.MaxLod, S.LargeLod, 4);
	F(TEXT("cave_opening_spacing"), S.OpeningSpacingM, 60.0f, 2000.0f);

	F(TEXT("cave_tunnel_width_min"), S.TunnelWidthMin, 3.5f, 16.0f);
	F(TEXT("cave_tunnel_width_max"), S.TunnelWidthMax, S.TunnelWidthMin, 16.0f);
	F(TEXT("cave_tunnel_length_min"), S.TunnelLengthMin, 14.0f, 140.0f);
	F(TEXT("cave_tunnel_length_max"), S.TunnelLengthMax, S.TunnelLengthMin, 160.0f);
	F(TEXT("cave_tunnel_chance"), S.TunnelChance, 0.0f, 1.0f);
	F(TEXT("cave_tunnel_fork_chance"), S.TunnelForkChance, 0.0f, 1.0f);
	F(TEXT("cave_shaft_chance"), S.ShaftChance, 0.0f, 1.0f);
	F(TEXT("cave_slope_gentle_deg"), S.SlopeGentleDeg, 0.0f, 40.0f);
	F(TEXT("cave_slope_steep_deg"), S.SlopeSteepDeg, S.SlopeGentleDeg, 55.0f);
	F(TEXT("cave_slope_steep_chance"), S.SlopeSteepChance, 0.0f, 1.0f);

	F(TEXT("cave_ravine_width_min"), S.RavineWidthMin, 3.0f, 24.0f);
	F(TEXT("cave_ravine_width_max"), S.RavineWidthMax, S.RavineWidthMin, 24.0f);
	F(TEXT("cave_ravine_length_min"), S.RavineLengthMin, 30.0f, 160.0f);
	F(TEXT("cave_ravine_length_max"), S.RavineLengthMax, S.RavineLengthMin, 160.0f);
	F(TEXT("cave_ravine_depth_min"), S.RavineDepthMin, 6.0f, 80.0f);
	F(TEXT("cave_ravine_depth_max"), S.RavineDepthMax, S.RavineDepthMin, 80.0f);
	F(TEXT("cave_ravine_chance"), S.RavineChance, 0.0f, 1.0f);
	F(TEXT("cave_ravine_open_chance"), S.RavineOpenChance, 0.0f, 1.0f);

	F(TEXT("cave_cavern_width_min"), S.CavernWidthMin, 12.0f, 80.0f);
	F(TEXT("cave_cavern_width_max"), S.CavernWidthMax, S.CavernWidthMin, 80.0f);
	F(TEXT("cave_cavern_height_min"), S.CavernHeightMin, 6.0f, 30.0f);
	F(TEXT("cave_cavern_height_max"), S.CavernHeightMax, S.CavernHeightMin, 30.0f);
	F(TEXT("cave_cavern_chance"), S.CavernChance, 0.0f, 1.0f);
	F(TEXT("cave_cavern_open_chance"), S.CavernOpenChance, 0.0f, 1.0f);
	I(TEXT("cave_cavern_lobes_min"), S.CavernLobesMin, 2, 8);
	I(TEXT("cave_cavern_lobes_max"), S.CavernLobesMax, S.CavernLobesMin, 8);
	F(TEXT("cave_pillar_chance"), S.PillarChance, 0.0f, 1.0f);
	if (S.bEnabled && S.Density <= 0.0f)
	{
		AstrosolLogFailure(TEXT("AstrosolCaves density"), TEXT("FAstrosolCaveSettings::Load"), TEXT("cave_density is 0, so no caves are generated"));
		S.bEnabled = false;
	}
	return S;
}

FName AstrosolCaves::NetworkLayerName()
{
	return FName(TEXT("Caves"));
}

FName AstrosolCaves::SurfaceLayerName()
{
	return FName(TEXT("CaveOpenings"));
}

void AstrosolCaves::RegisterLayers(
	const FAstrosolCaveSettings& Settings,
	const FAstrosolRockSettings& Rocks,
	TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out)
{
	if (!Settings.bEnabled)
	{
		return;
	}
	TSharedRef<AstrosolCavesImpl::FCaveWorld, ESPMode::ThreadSafe> World = MakeShared<AstrosolCavesImpl::FCaveWorld, ESPMode::ThreadSafe>();
	World->S = Settings;
	World->ClearCenters.Add(Rocks.SpawnClearCenter);
	Out.Add(MakeShared<AstrosolCavesImpl::FSurfaceLayer, ESPMode::ThreadSafe>(World));
	Out.Add(MakeShared<AstrosolCavesImpl::FDeepLayer, ESPMode::ThreadSafe>(World));
}
