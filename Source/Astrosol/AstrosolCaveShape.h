#pragma once

/**
 * Cave shape math. Distances are meters. A negative distance is cave air.
 * Terrain density is -distance / 5, matching (Z - Height) / 5.
 *
 * Define ASTROSOL_CAVE_SHAPE_STANDALONE to compile this header without Unreal.
 */
#ifdef ASTROSOL_CAVE_SHAPE_STANDALONE
#include <cmath>
#else
#include "CoreMinimal.h"
#endif

namespace AstrosolCaveShape
{
	typedef unsigned int FBits;

	inline float Min(float A, float B) { return A < B ? A : B; }
	inline float Max(float A, float B) { return A > B ? A : B; }
	inline float Abs(float A) { return A < 0.0f ? -A : A; }
	inline float Clamp(float V, float Lo, float Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
	inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
#ifdef ASTROSOL_CAVE_SHAPE_STANDALONE
	inline float Sqrt(float V) { return std::sqrt(V > 0.0f ? V : 0.0f); }
	inline int FloorInt(float V) { return static_cast<int>(std::floor(V)); }
#else
	inline float Sqrt(float V) { return FMath::Sqrt(FMath::Max(V, 0.0f)); }
	inline int FloorInt(float V) { return FMath::FloorToInt32(V); }
#endif

	constexpr float Far = 1.0e6f;
	/** Share of the tunnel radius that lies below the centerline. */
	constexpr float TunnelFloor = 0.6f;
	/** How far a ravine keeps cutting above its recorded top. */
	constexpr float RavineSky = 40.0f;
	constexpr float RavineBottomShare = 0.4f;
	constexpr int MaxPillars = 3;

	inline float Smooth01(float T)
	{
		const float U = Clamp(T, 0.0f, 1.0f);
		return U * U * (3.0f - 2.0f * U);
	}

	inline FBits Mix(FBits N)
	{
		N ^= N >> 16;
		N *= 0x7feb352dU;
		N ^= N >> 15;
		N *= 0x846ca68bU;
		N ^= N >> 16;
		return N;
	}

	inline float Lattice(int X, int Y, int Z, FBits Seed)
	{
		const FBits H = Mix((static_cast<FBits>(X) * 0x8da6b343U) ^ (static_cast<FBits>(Y) * 0xd8163841U) ^ (static_cast<FBits>(Z) * 0xcb1ab31fU) ^ Seed);
		return static_cast<float>(H & 0xffffU) * (2.0f / 65535.0f) - 1.0f;
	}

	inline float Noise3(float X, float Y, float Z, FBits Seed)
	{
		const int X0 = FloorInt(X), Y0 = FloorInt(Y), Z0 = FloorInt(Z);
		const float Tx = Smooth01(X - X0), Ty = Smooth01(Y - Y0), Tz = Smooth01(Z - Z0);
		const float A = Lerp(Lattice(X0, Y0, Z0, Seed), Lattice(X0 + 1, Y0, Z0, Seed), Tx);
		const float B = Lerp(Lattice(X0, Y0 + 1, Z0, Seed), Lattice(X0 + 1, Y0 + 1, Z0, Seed), Tx);
		const float C = Lerp(Lattice(X0, Y0, Z0 + 1, Seed), Lattice(X0 + 1, Y0, Z0 + 1, Seed), Tx);
		const float D = Lerp(Lattice(X0, Y0 + 1, Z0 + 1, Seed), Lattice(X0 + 1, Y0 + 1, Z0 + 1, Seed), Tx);
		return Lerp(Lerp(A, B, Ty), Lerp(C, D, Ty), Tz);
	}

	inline float Noise2(float X, float Y, FBits Seed)
	{
		const int X0 = FloorInt(X), Y0 = FloorInt(Y);
		const float Tx = Smooth01(X - X0), Ty = Smooth01(Y - Y0);
		return Lerp(
			Lerp(Lattice(X0, Y0, 7, Seed), Lattice(X0 + 1, Y0, 7, Seed), Tx),
			Lerp(Lattice(X0, Y0 + 1, 7, Seed), Lattice(X0 + 1, Y0 + 1, 7, Seed), Tx),
			Ty);
	}

	/** Outward wall offset in about -0.6..1.4. Bulges, sharp ridges, and stacked ledges. */
	inline float WallOffset(float X, float Y, float Z, FBits Seed)
	{
		const float Bulge = Noise3(X * 0.09f, Y * 0.09f, Z * 0.11f, Seed);
		const float Ridge = 0.45f - 1.6f * Abs(Noise3(X * 0.27f, Y * 0.27f, Z * 0.27f, Seed + 19U));
		// Sawtooth strata: a flat shelf, then a slope back in.
		const float Strata = (Z + Bulge * 1.5f) * 0.28f;
		const float Phase = Strata - static_cast<float>(FloorInt(Strata));
		const float Ledge = Phase < 0.15f ? Phase / 0.15f : 1.0f - (Phase - 0.15f) / 0.85f;
		return 0.35f + 0.75f * Bulge + 0.45f * Ridge + 0.6f * (Ledge - 0.4f);
	}

	/** Largest outward reach of WallOffset times the amplitude. */
	constexpr float WallReach = 1.8f;

	enum EKind : unsigned char
	{
		Tunnel,
		Shaft,
		Ravine,
		Cavern
	};

	struct FVec
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
	};

	struct FPillar
	{
		float X = 0.0f, Y = 0.0f, R = 0.0f;
	};

	/**
	 * Tunnel: A, B on the centerline; R0, R1 radii.
	 * Shaft: A, B on the axis; R0, R1 radii.
	 * Ravine: A.Z, B.Z top; R0, R1 half widths; D0, D1 depths.
	 * Cavern: A center; R0, R1 horizontal radii; D0 vertical radius; D1 floor height; Yaw as (B.X, B.Y).
	 */
	struct FPiece
	{
		FVec A, B;
		float R0 = 2.0f, R1 = 2.0f;
		float D0 = 0.0f, D1 = 0.0f;
		float Rough = 1.0f;
		FVec Lo, Hi;
		EKind Kind = Tunnel;
		unsigned char MaxLod = 1;
		unsigned char bOpen = 0;
		unsigned char PillarCount = 0;
		unsigned char bUneven = 0;
		FPillar Pillars[MaxPillars];
	};

	inline float SegmentT(float Px, float Py, float Ax, float Ay, float Bx, float By)
	{
		const float Dx = Bx - Ax, Dy = By - Ay;
		const float Len2 = Dx * Dx + Dy * Dy;
		return Len2 > 1.0e-6f ? Clamp(((Px - Ax) * Dx + (Py - Ay) * Dy) / Len2, 0.0f, 1.0f) : 0.0f;
	}

	inline void FinishBounds(FPiece& P)
	{
		const float Pad = P.Rough * WallReach + 1.5f;
		if (P.Kind == Cavern)
		{
			const float R = Max(P.R0, P.R1) + Pad;
			P.Lo = { P.A.X - R, P.A.Y - R, P.D1 - 3.0f };
			P.Hi = { P.A.X + R, P.A.Y + R, P.A.Z + P.D0 + Pad };
			return;
		}
		const float R = Max(P.R0, P.R1) + Pad;
		P.Lo = { Min(P.A.X, P.B.X) - R, Min(P.A.Y, P.B.Y) - R, Min(P.A.Z, P.B.Z) - R };
		P.Hi = { Max(P.A.X, P.B.X) + R, Max(P.A.Y, P.B.Y) + R, Max(P.A.Z, P.B.Z) + R };
		if (P.Kind == Ravine)
		{
			P.Lo.Z = Min(P.A.Z - P.D0, P.B.Z - P.D1) - 2.0f;
			P.Hi.Z = Max(P.A.Z, P.B.Z) + (P.bOpen ? RavineSky : 3.0f);
		}
	}

	inline bool Inside(const FPiece& P, float X, float Y, float Z)
	{
		return X >= P.Lo.X && X <= P.Hi.X && Y >= P.Lo.Y && Y <= P.Hi.Y && Z >= P.Lo.Z && Z <= P.Hi.Z;
	}

	/**
	 * Smooth distance of one piece. OutFloor is the distance above the floor (positive in air),
	 * kept apart so roughness does not roughen walkable floors.
	 */
	inline float BaseDistance(const FPiece& P, float X, float Y, float Z, float& OutFloor)
	{
		OutFloor = -Far;
		switch (P.Kind)
		{
		case Tunnel:
		{
			const float T = SegmentT(X, Y, P.A.X, P.A.Y, P.B.X, P.B.Y);
			const float Dx = X - Lerp(P.A.X, P.B.X, T);
			const float Dy = Y - Lerp(P.A.Y, P.B.Y, T);
			const float Dz = Z - Lerp(P.A.Z, P.B.Z, T);
			const float R = Lerp(P.R0, P.R1, T);
			const float H = Sqrt(Dx * Dx + Dy * Dy);
			OutFloor = -(Dz + R * TunnelFloor);
			// Below the centerline the walls stay steep, so the floor is wide.
			const float V = Dz > 0.0f ? Dz * 1.05f : -Dz * 0.45f;
			return Sqrt(H * H + V * V) - R;
		}
		case Shaft:
		{
			const float Ex = P.B.X - P.A.X, Ey = P.B.Y - P.A.Y, Ez = P.B.Z - P.A.Z;
			const float Len2 = Ex * Ex + Ey * Ey + Ez * Ez;
			const float T = Len2 > 1.0e-6f ? Clamp(((X - P.A.X) * Ex + (Y - P.A.Y) * Ey + (Z - P.A.Z) * Ez) / Len2, 0.0f, 1.0f) : 0.0f;
			const float Dx = X - (P.A.X + Ex * T), Dy = Y - (P.A.Y + Ey * T), Dz = Z - (P.A.Z + Ez * T);
			return Sqrt(Dx * Dx + Dy * Dy + Dz * Dz) - Lerp(P.R0, P.R1, T);
		}
		case Ravine:
		{
			const float T = SegmentT(X, Y, P.A.X, P.A.Y, P.B.X, P.B.Y);
			const float Dx = X - Lerp(P.A.X, P.B.X, T);
			const float Dy = Y - Lerp(P.A.Y, P.B.Y, T);
			const float Top = Lerp(P.A.Z, P.B.Z, T);
			const float Depth = Max(Lerp(P.D0, P.D1, T), 0.5f);
			const float Bottom = Top - Depth;
			const float Up = Clamp((Z - Bottom) / Depth, 0.0f, 1.0f);
			const float Half = Lerp(P.R0, P.R1, T) * Lerp(RavineBottomShare, 1.0f, Up);
			OutFloor = Bottom - Z;
			if (!P.bOpen)
			{
				OutFloor = Max(OutFloor, Z - Top);
			}
			return Sqrt(Dx * Dx + Dy * Dy) - Half;
		}
		case Cavern:
		default:
		{
			const float Wx = X - P.A.X, Wy = Y - P.A.Y;
			const float Lx = (Wx * P.B.X + Wy * P.B.Y) / P.R0;
			const float Ly = (-Wx * P.B.Y + Wy * P.B.X) / P.R1;
			float Lz = (Z - P.A.Z) / P.D0;
			if (Lz < 0.0f)
			{
				Lz *= 0.6f;
			}
			const float K = Sqrt(Lx * Lx + Ly * Ly + Lz * Lz);
			// Blend the scale so the distance is close to meters in both directions.
			const float Rh = 0.5f * (P.R0 + P.R1);
			const float Share = K > 1.0e-4f ? Abs(Lz) / K : 0.0f;
			const float Scale = Lerp(Rh, P.D0, Share * Share);
			OutFloor = P.D1 - Z;
			return (K - 1.0f) * Scale;
		}
		}
	}

	/** Rough distance of one piece, or Far outside its bounds. */
	inline float Distance(const FPiece& P, float X, float Y, float Z, FBits Seed, bool bDetail)
	{
		if (!Inside(P, X, Y, Z))
		{
			return Far;
		}
		float Floor;
		float Wall = BaseDistance(P, X, Y, Z, Floor);
		const float Reach = P.Rough * WallReach;
		if (Wall > Reach + 1.5f || Floor > 2.5f)
		{
			return Max(Wall, Floor);
		}
		if (bDetail && P.Rough > 0.0f && Wall > -P.Rough - 1.5f)
		{
			float Offset = WallOffset(X, Y, Z, Seed) * P.Rough;
			// Never bite far into a narrow passage.
			Offset = Max(Offset, -0.25f * Min(P.R0, P.R1));
			Wall -= Offset;
		}
		if (P.Kind == Cavern)
		{
			if (P.bUneven && bDetail)
			{
				Floor += 0.9f * Noise2(X * 0.11f, Y * 0.11f, Seed + 77U) + 0.3f * Noise2(X * 0.3f, Y * 0.3f, Seed + 78U);
			}
			for (int I = 0; I < P.PillarCount; ++I)
			{
				const FPillar& Pillar = P.Pillars[I];
				const float Dx = X - Pillar.X, Dy = Y - Pillar.Y;
				const float Span = Max(P.A.Z + P.D0 - P.D1, 2.0f);
				// Hourglass: narrow waist, flared foot and head.
				const float Mid = Abs(Clamp((Z - P.D1) / Span, 0.0f, 1.0f) - 0.45f) * 2.0f;
				const float R = Pillar.R * (1.0f + 1.3f * Mid * Mid);
				Floor = Max(Floor, R - Sqrt(Dx * Dx + Dy * Dy));
			}
		}
		return Max(Wall, Floor);
	}
}
