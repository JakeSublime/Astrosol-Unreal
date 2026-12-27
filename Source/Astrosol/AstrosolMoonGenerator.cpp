#include "AstrosolMoonGenerator.h"
#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "VoxelMaterialBuilder.h"

const FColor FAstrosolMoonGeneratorInstance::IceColor(186, 214, 230);

TVoxelSharedRef<FVoxelGeneratorInstance> UAstrosolMoonGenerator::GetInstance()
{
	return MakeVoxelShared<FAstrosolMoonGeneratorInstance>(*this);
}

FAstrosolMoonGeneratorInstance::FAstrosolMoonGeneratorInstance(UAstrosolMoonGenerator& Generator)
	: Super(&Generator)
	, GroundOffset(AstrosolGameConfig::GetFloat(TEXT("ground_offset"), Generator.GroundOffset))
	, GroundColor(Generator.GroundColor)
	, Seed(AstrosolGameConfig::GetWorldSeed())
	, BaseHeight(FMath::Max(
		AstrosolGameConfig::GetFloat(TEXT("ground_offset"), Generator.GroundOffset),
		static_cast<float>(AstrosolGameConfig::GetInt(TEXT("column_depth"), 150))))
	, HillAmplitude(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("hill_amplitude"), 1.0f), 0.0f))
	, ColumnDepth(FMath::Max(AstrosolGameConfig::GetInt(TEXT("column_depth"), 150), 8))
	, BedrockThickness(FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("bedrock_thickness"), 6), 1, 32))
	, CraterDepthScale(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("crater_depth_scale"), 0.50f), 0.0f))
	, CraterMinDepth(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("crater_min_depth"), 2.5f), 0.0f))
	, RimMinRadius(AstrosolGameConfig::GetInt(TEXT("crater_rim_min_radius"), 8))
	, RimGain(AstrosolGameConfig::GetFloat(TEXT("crater_rim_gain"), 0.08f))
	, RimHeightMax(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("crater_rim_height_max"), 8.0f), 0.0f))
	, RimWidthScale(AstrosolGameConfig::GetFloat(TEXT("crater_rim_width_scale"), 0.22f))
	, RimWidthMin(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("crater_rim_width_min"), 2.0f), 0.0f))
	, RimWidthMax(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("crater_rim_width_max"), 28.0f), RimWidthMin))
	, IceMinRadius(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("ice_min_radius"), 6.0f), 0.0f))
	, IceVolumeFraction(FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("ice_volume_fraction"), 0.10f), 0.0f, 1.0f))
	, MaxCraterDepth(0.0f)
{
	LoadTier(0, TEXT("micro"), 8, 2, 4, 0.75f, 41, false, 0);
	LoadTier(1, TEXT("small"), 14, 3, 7, 0.90f, 17, false, 0);
	LoadTier(2, TEXT("medium"), 32, 6, 15, 0.70f, 91, false, 0);
	LoadTier(3, TEXT("large"), 96, 12, 25, 0.40f, 240, false, 0);
	LoadTier(4, TEXT("huge"), 120, 22, 35, 0.32f, 613, false, 0);
	LoadTier(5, TEXT("wide"), 180, 40, 70, 0.28f, 503, false, 0);
	LoadTier(6, TEXT("basin"), 280, 90, 113, 0.24f, 809, true, 10);

	float Nested = 0.0f;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Nested = FMath::Max(Nested, CraterDepth(static_cast<float>(Tiers[Index].RadiusMax)));
	}
	float Large = 0.0f;
	for (int32 Index = 4; Index < 7; ++Index)
	{
		Large = FMath::Max(Large, CraterDepth(static_cast<float>(Tiers[Index].RadiusMax)));
	}
	MaxCraterDepth = Large + Nested;
}

void FAstrosolMoonGeneratorInstance::LoadTier(
	int32 Index,
	const TCHAR* Name,
	int32 Cell,
	int32 RadiusMin,
	int32 RadiusMax,
	float Rarity,
	int32 Salt,
	bool bBasin,
	int32 BasinRim)
{
	FCraterTier& Tier = Tiers[Index];
	const FString Prefix = FString::Printf(TEXT("crater_%s_"), Name);
	Tier.Cell = FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("cell")), Cell), 4);
	Tier.RadiusMin = FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("radius_min")), RadiusMin), 1);
	Tier.RadiusMax = FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("radius_max")), RadiusMax), Tier.RadiusMin);
	Tier.Rarity = FMath::Clamp(AstrosolGameConfig::GetFloat(*(Prefix + TEXT("rarity")), Rarity), 0.0f, 1.0f);
	Tier.Salt = Salt;
	Tier.bBasin = bBasin;
	Tier.BasinRim = bBasin ? FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("rim")), BasinRim), 0) : 0;
}

void FAstrosolMoonGeneratorInstance::Init(const FVoxelGeneratorInit& InitStruct)
{
	if (BaseHeight <= 0.f || HillAmplitude < 0.f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator init"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(TEXT("BaseHeight=%f HillAmplitude=%f Seed=%d"), BaseHeight, HillAmplitude, Seed));
	}

	const float OriginHeight = SampleColumn(0.f, 0.f).Height;
	if (OriginHeight < 1.f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator surface height"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(
				TEXT("Origin surface is %.2f voxels; BaseHeight=%.2f HillAmplitude=%.2f. Surface should stay above Z=0."),
				OriginHeight,
				BaseHeight,
				HillAmplitude));
	}
}

int32 FAstrosolMoonGeneratorInstance::Mix(int32 N)
{
	N &= 0x7fffffff;
	N = (N ^ (N >> 13)) * 1274126177;
	N &= 0x7fffffff;
	N = (N ^ (N >> 15)) * 1103515245;
	N &= 0x7fffffff;
	return N;
}

int32 FAstrosolMoonGeneratorInstance::MixSeed(int32 N) const
{
	return Mix(N ^ Seed ^ (Seed >> 17));
}

int32 FAstrosolMoonGeneratorInstance::Hash2(int32 X, int32 Y) const
{
	return MixSeed(X * 374761393 + Y * 668265263 + 1442695041);
}

int32 FAstrosolMoonGeneratorInstance::PosMod(int32 A, int32 B)
{
	if (B == 0)
	{
		return 0;
	}
	const int32 Mod = A % B;
	return Mod < 0 ? Mod + B : Mod;
}

int32 FAstrosolMoonGeneratorInstance::FloorDiv(int32 A, int32 B)
{
	return (A - PosMod(A, B)) / B;
}

float FAstrosolMoonGeneratorInstance::HashToUnit(int32 X, int32 Y) const
{
	return static_cast<float>(Hash2(X, Y) & 0xffff) / 65535.f;
}

float FAstrosolMoonGeneratorInstance::SeedPhase() const
{
	const int32 Folded = Seed ^ (Seed >> 16);
	return static_cast<float>(Folded & 0xffff) * (UE_TWO_PI / 65536.0f);
}

float FAstrosolMoonGeneratorInstance::ValueNoise(v_flt X, v_flt Y, int32 Period) const
{
	const int32 Ix = FMath::FloorToInt(X);
	const int32 Iy = FMath::FloorToInt(Y);
	const int32 X0 = FloorDiv(Ix, Period);
	const int32 Y0 = FloorDiv(Iy, Period);
	const float Tx = static_cast<float>(PosMod(Ix, Period)) / static_cast<float>(Period);
	const float Ty = static_cast<float>(PosMod(Iy, Period)) / static_cast<float>(Period);
	const float Sx = Tx * Tx * (3.f - 2.f * Tx);
	const float Sy = Ty * Ty * (3.f - 2.f * Ty);
	const float V00 = HashToUnit(X0, Y0);
	const float V10 = HashToUnit(X0 + 1, Y0);
	const float V01 = HashToUnit(X0, Y0 + 1);
	const float V11 = HashToUnit(X0 + 1, Y0 + 1);
	return FMath::Lerp(FMath::Lerp(V00, V10, Sx), FMath::Lerp(V01, V11, Sx), Sy);
}

float FAstrosolMoonGeneratorInstance::SampleHills(v_flt X, v_flt Y) const
{
	const float Phase = SeedPhase();
	float N = FMath::Sin(X * 0.018f + Y * 0.010f + Phase) * 0.50f;
	N += FMath::Sin(X * -0.011f + Y * 0.021f + 1.3f + Phase) * 0.30f;
	N += (ValueNoise(X, Y, 24) * 2.f - 1.f) * 0.05f;
	return N * HillAmplitude;
}

float FAstrosolMoonGeneratorInstance::CraterDepth(float Radius) const
{
	return FMath::Max(Radius * CraterDepthScale, CraterMinDepth);
}

float FAstrosolMoonGeneratorInstance::RimHeight(float Radius) const
{
	if (Radius <= static_cast<float>(RimMinRadius))
	{
		return 0.0f;
	}
	return FMath::Min((Radius - static_cast<float>(RimMinRadius)) * RimGain, RimHeightMax);
}

float FAstrosolMoonGeneratorInstance::RimWidth(float Radius, float RimH) const
{
	if (RimH <= 0.0f)
	{
		return 0.0f;
	}
	return FMath::Clamp(Radius * RimWidthScale, RimWidthMin, RimWidthMax);
}

float FAstrosolMoonGeneratorInstance::OuterRimDrop(float Dist, float Radius, float RimW, float RimH) const
{
	const float Outward = (Dist - Radius) / FMath::Max(RimW, 0.001f);
	const float Outer = Outward * Outward * (3.0f - 2.0f * Outward);
	return -RimH * (1.0f - Outer);
}

bool FAstrosolMoonGeneratorInstance::IceOnBowl(
	float Radius,
	float Dx,
	float Dy,
	bool bOnFloor,
	bool bOnWall) const
{
	if (Radius < IceMinRadius || IceVolumeFraction <= 0.0f || (!bOnFloor && !bOnWall))
	{
		return false;
	}

	// Sun tilt leans toward Unreal +Y, so the majority-shaded bowl side is -Y.
	const FVector2D ShadeDir(0.0f, -1.0f);
	const FVector2D Offset(Dx, Dy);
	if (Offset.SizeSquared() < 0.0001f)
	{
		return false;
	}

	const float Align = FVector2D::DotProduct(Offset.GetSafeNormal(), ShadeDir);
	const float HalfAngleDeg = IceVolumeFraction * 180.0f;
	const float MinAlign = FMath::Cos(FMath::DegreesToRadians(HalfAngleDeg));
	return Align >= MinAlign;
}

FAstrosolMoonGeneratorInstance::FCraterHit FAstrosolMoonGeneratorInstance::CombineHits(const FCraterHit& A, const FCraterHit& B) const
{
	FCraterHit Out;
	Out.bIce = A.bIce || B.bIce;
	Out.bCovered = A.bCovered || B.bCovered;
	if (A.Drop > 0.0f || B.Drop > 0.0f)
	{
		Out.Drop = FMath::Max(A.Drop, B.Drop);
	}
	else
	{
		Out.Drop = FMath::Min(A.Drop, B.Drop);
	}
	return Out;
}

FAstrosolMoonGeneratorInstance::FCraterHit FAstrosolMoonGeneratorInstance::SampleTier(v_flt X, v_flt Y, const FCraterTier& Tier) const
{
	FCraterHit Best;
	if (Tier.Cell <= 0)
	{
		return Best;
	}

	const int32 CellX = FloorDiv(FMath::FloorToInt(X), Tier.Cell);
	const int32 CellY = FloorDiv(FMath::FloorToInt(Y), Tier.Cell);
	for (int32 DyCell = -1; DyCell <= 1; ++DyCell)
	{
		for (int32 DxCell = -1; DxCell <= 1; ++DxCell)
		{
			const int32 CxCell = CellX + DxCell;
			const int32 CyCell = CellY + DyCell;
			const int32 Hash = Hash2(CxCell + Tier.Salt, CyCell - Tier.Salt);
			if (static_cast<float>(PosMod(Hash, 1000)) / 1000.0f >= Tier.Rarity)
			{
				continue;
			}

			const int32 Span = Tier.RadiusMax - Tier.RadiusMin + 1;
			const int32 RadiusI = Tier.RadiusMin + PosMod(Hash >> 3, Span);
			if (RadiusI <= 0)
			{
				continue;
			}

			const float Radius = static_cast<float>(RadiusI);
			const float CenterX = static_cast<float>(CxCell * Tier.Cell + PosMod(Hash >> 9, Tier.Cell));
			const float CenterY = static_cast<float>(CyCell * Tier.Cell + PosMod(Hash >> 17, Tier.Cell));
			const float Dx = X - CenterX;
			const float Dy = Y - CenterY;
			const float DistSq = Dx * Dx + Dy * Dy;
			const float Depth = CraterDepth(Radius);
			const float RimH = RimHeight(Radius);
			const float RimW = RimWidth(Radius, RimH);
			const float Limit = Radius + RimW;
			if (DistSq >= Limit * Limit)
			{
				continue;
			}

			const float Dist = FMath::Sqrt(DistSq);
			FCraterHit Hit;
			Hit.bCovered = true;
			float FloorR = 0.0f;
			bool bOnFloor = false;
			bool bOnWall = false;
			if (Tier.bBasin)
			{
				const float Inner = static_cast<float>(FMath::Clamp(Tier.BasinRim, 0, RadiusI));
				const float BasinFloor = Radius - Inner;
				FloorR = BasinFloor;
				if (Dist <= BasinFloor)
				{
					Hit.Drop = Depth;
					bOnFloor = true;
				}
				else if (Dist <= Radius)
				{
					const float Blend = (Dist - (Radius - Inner)) / FMath::Max(Inner, 0.001f);
					Hit.Drop = FMath::Lerp(Depth, -RimH, Blend);
					bOnWall = true;
				}
				else
				{
					Hit.Drop = OuterRimDrop(Dist, Radius, RimW, RimH);
				}
			}
			else
			{
				const float Fraction = FMath::Lerp(0.50f, 10.0f / 90.0f, FMath::Clamp((Radius - 4.0f) / (22.0f - 4.0f), 0.0f, 1.0f));
				const float WallRun = FMath::Clamp(Radius * Fraction, 0.0f, FMath::Max(Radius - 0.001f, 0.0f));
				FloorR = Radius - WallRun;
				if (Dist <= FloorR)
				{
					Hit.Drop = Depth;
					bOnFloor = true;
				}
				else if (Dist <= Radius)
				{
					Hit.Drop = FMath::Lerp(Depth, -RimH, (Dist - FloorR) / FMath::Max(WallRun, 0.001f));
					bOnWall = true;
				}
				else
				{
					Hit.Drop = OuterRimDrop(Dist, Radius, RimW, RimH);
				}
			}

			Hit.bIce = IceOnBowl(Radius, Dx, Dy, bOnFloor, bOnWall);
			Best = CombineHits(Best, Hit);
		}
	}
	return Best;
}

FAstrosolMoonGeneratorInstance::FColumnSample FAstrosolMoonGeneratorInstance::SampleColumn(v_flt X, v_flt Y) const
{
	FCraterHit Small;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Small = CombineHits(Small, SampleTier(X, Y, Tiers[Index]));
	}

	FCraterHit Large;
	for (int32 Index = 4; Index < 7; ++Index)
	{
		Large = CombineHits(Large, SampleTier(X, Y, Tiers[Index]));
	}

	// Micro through large stay separate. Huge, wide, and basin may hold those smaller bowls.
	const float Drop = Large.Drop + Small.Drop;
	const float Raw = BaseHeight + SampleHills(X, Y) - Drop;
	FColumnSample Sample;
	Sample.Height = FMath::Max(static_cast<float>(BedrockThickness + 1), Raw);
	Sample.bIce = Small.bIce || Large.bIce;
	return Sample;
}

v_flt FAstrosolMoonGeneratorInstance::GetValueImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const
{
	const float Height = SampleColumn(X, Y).Height;
	return (Z - Height) / 5.f;
}

FVoxelMaterial FAstrosolMoonGeneratorInstance::GetMaterialImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const
{
	const FColumnSample Sample = SampleColumn(X, Y);
	FVoxelMaterialBuilder Builder;
	Builder.SetMaterialConfig(EVoxelMaterialConfig::RGB);
	const bool bIceSheet = Sample.bIce && Z >= Sample.Height - 1.25f && Z <= Sample.Height + 0.75f;
	Builder.SetColor(bIceSheet ? IceColor : GroundColor);
	return Builder.Build();
}

TVoxelRange<v_flt> FAstrosolMoonGeneratorInstance::GetValueRangeImpl(const FVoxelIntBox& Bounds, int32 LOD, const FVoxelItemStack& Items) const
{
	const float MinHeight = FMath::Max(static_cast<float>(BedrockThickness + 1), BaseHeight - HillAmplitude - MaxCraterDepth);
	const float MaxHeight = BaseHeight + HillAmplitude + RimHeightMax;
	const TVoxelRange<v_flt> Height(MinHeight, MaxHeight);
	TVoxelRange<v_flt> Value = TVoxelRange<v_flt>(Bounds.Min.Z, Bounds.Max.Z) - Height;
	Value /= 5.f;
	return Value;
}

FVector FAstrosolMoonGeneratorInstance::GetUpVector(v_flt X, v_flt Y, v_flt Z) const
{
	return FVector::UpVector;
}
