#include "AstrosolMoonGenerator.h"
#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "AstrosolWorldLayout.h"
#include "Engine/World.h"
#include "Misc/ScopeRWLock.h"
#include "VoxelGenerators/VoxelGeneratorInit.h"
#include "VoxelMaterialBuilder.h"
#include "VoxelWorld.h"

const FColor FAstrosolMoonGeneratorInstance::IceColor(186, 214, 230);

namespace
{
	const TCHAR* OreSections[] = {
		TEXT("cristobalite"),
		TEXT("native_iron"),
		TEXT("native_copper"),
		TEXT("anorthite"),
		TEXT("troilite"),
		TEXT("ilmenite"),
		TEXT("taenite"),
		TEXT("chromite"),
		TEXT("thorite"),
		TEXT("merrillite"),
		TEXT("olivine"),
		TEXT("diamond"),
		TEXT("zircon"),
		TEXT("wolframite")
	};

	const int32 OreMaterialIndices[] = {
		FAstrosolMoonGeneratorInstance::MatCristobalite,
		FAstrosolMoonGeneratorInstance::MatNativeIron,
		FAstrosolMoonGeneratorInstance::MatNativeCopper,
		FAstrosolMoonGeneratorInstance::MatAnorthite,
		FAstrosolMoonGeneratorInstance::MatTroilite,
		FAstrosolMoonGeneratorInstance::MatIlmenite,
		FAstrosolMoonGeneratorInstance::MatTaenite,
		FAstrosolMoonGeneratorInstance::MatChromite,
		FAstrosolMoonGeneratorInstance::MatThorite,
		FAstrosolMoonGeneratorInstance::MatMerrillite,
		FAstrosolMoonGeneratorInstance::MatOlivine,
		FAstrosolMoonGeneratorInstance::MatDiamond,
		FAstrosolMoonGeneratorInstance::MatZircon,
		FAstrosolMoonGeneratorInstance::MatWolframite
	};

	int32 SiteSpanForRarity(const FString& Rarity)
	{
		const FString Word = Rarity.ToLower();
		if (Word == TEXT("common"))
		{
			return 4;
		}
		if (Word == TEXT("fairly common"))
		{
			return 5;
		}
		if (Word == TEXT("somewhat common"))
		{
			return 6;
		}
		if (Word == TEXT("uncommon"))
		{
			return 8;
		}
		if (Word == TEXT("somewhat scarce"))
		{
			return 10;
		}
		if (Word == TEXT("scarce"))
		{
			return 14;
		}
		if (Word == TEXT("fairly rare"))
		{
			return 20;
		}
		if (Word == TEXT("rare"))
		{
			return 28;
		}
		return 7;
	}
}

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
		static_cast<float>(AstrosolGameConfig::GetInt(TEXT("column_depth"), 2000))))
	, HillAmplitude(FMath::Max(AstrosolGameConfig::GetFloat(TEXT("hill_amplitude"), 2.5f), 0.0f))
	, ColumnDepth(FMath::Max(AstrosolGameConfig::GetInt(TEXT("column_depth"), 2000), 8))
	, BedrockThickness(FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("bedrock_thickness"), 3), 1, 32))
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
	, CraterWallAngleDeg(FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("crater_wall_angle"), 45.0f), 1.0f, 89.0f))
	, CraterInternalRarity(FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("crater_internal_rarity"), 0.25f), 0.0f, 1.0f))
	, CraterWallRarity(FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("crater_wall_rarity"), 0.083333f), 0.0f, 1.0f))
	, WalkableFloorTan(FMath::Tan(FMath::DegreesToRadians(
		FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("walkable_floor_angle"), 60.0f), 1.0f, 89.0f))))
	, MaxCraterDepth(0.0f)
{
	LoadTier(0, TEXT("micro"), 8, 2, 4, 0.5025f, 41, false, 0);
	LoadTier(1, TEXT("small"), 14, 3, 7, 0.603f, 17, false, 0);
	LoadTier(2, TEXT("medium"), 32, 6, 15, 0.469f, 91, false, 0);
	LoadTier(3, TEXT("large"), 96, 12, 25, 0.268f, 240, false, 0);
	LoadTier(4, TEXT("huge"), 120, 22, 35, 0.2144f, 613, false, 0);
	LoadTier(5, TEXT("wide"), 180, 40, 70, 0.1876f, 503, false, 0);
	LoadTier(6, TEXT("basin"), 280, 90, 113, 0.1608f, 809, true, 10);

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

	LayerEnds[0] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("regolith_end"), 5));
	LayerEnds[1] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("layer1_end"), 250));
	LayerEnds[2] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("layer2_end"), 500));
	LayerEnds[3] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("layer3_end"), 750));
	LayerEnds[4] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("layer4_end"), 1000));
	LayerEnds[5] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("layer5_end"), 1250));
	LayerEnds[6] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("layer6_end"), 1500));
	LayerEnds[7] = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("layer7_end"), 1750));

	OreSiteSize = FMath::Max(AstrosolGameConfig::GetInt(TEXT("ore_site_size"), 10), 1);
	OrePocketPeriod = FMath::Max(AstrosolGameConfig::GetInt(TEXT("ore_pocket_period"), 3), 1);
	OrePocketThreshold = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("ore_pocket_threshold"), 0.82f), 0.0f, 1.0f);
	LoadOres();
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
	Tier.Index = Index;
	Tier.Cell = FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("cell")), Cell), 4);
	Tier.RadiusMin = FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("radius_min")), RadiusMin), 1);
	Tier.RadiusMax = FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("radius_max")), RadiusMax), Tier.RadiusMin);
	Tier.Rarity = FMath::Clamp(AstrosolGameConfig::GetFloat(*(Prefix + TEXT("rarity")), Rarity), 0.0f, 1.0f);
	Tier.Salt = Salt;
	Tier.bBasin = bBasin;
	Tier.BasinRim = bBasin ? FMath::Max(AstrosolGameConfig::GetInt(*(Prefix + TEXT("rim")), BasinRim), 0) : 0;
}

void FAstrosolMoonGeneratorInstance::LoadOres()
{
	Ores.Reset();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(OreSections); ++Index)
	{
		const FString Section = OreSections[Index];
		const FString MinKey = Section + TEXT(".min_depth");
		const FString MaxKey = Section + TEXT(".max_depth");
		const FString MinText = AstrosolGameConfig::GetString(*MinKey, FString());
		const FString MaxText = AstrosolGameConfig::GetString(*MaxKey, FString());
		if (MinText.IsEmpty() || MaxText.IsEmpty())
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonGenerator ore window"),
				TEXT("FAstrosolMoonGeneratorInstance::LoadOres"),
				FString::Printf(TEXT("Config/ores.cfg [%s] is missing min_depth or max_depth"), *Section));
			continue;
		}

		FOreDef Ore;
		Ore.Section = Section;
		Ore.MaterialIndex = OreMaterialIndices[Index];
		Ore.MinDepth = FCString::Atof(*MinText);
		Ore.MaxDepth = FCString::Atof(*MaxText);
		const FString Rarity = AstrosolGameConfig::GetString(*(Section + TEXT(".rarity")), FString());
		Ore.SiteSpan = FMath::Max(AstrosolGameConfig::GetInt(*(Section + TEXT(".site_span")), SiteSpanForRarity(Rarity)), 1);
		Ore.Salt = AstrosolGameConfig::GetInt(*(Section + TEXT(".salt")), 10007 + Index * 97);

		const FString PointsText = AstrosolGameConfig::GetString(*(Section + TEXT(".points")), FString());
		TArray<FString> Parts;
		PointsText.ParseIntoArray(Parts, TEXT(","), true);
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			FString DepthText;
			FString PercentText;
			if (!Part.Split(TEXT(":"), &DepthText, &PercentText))
			{
				AstrosolLogFailure(
					TEXT("AstrosolMoonGenerator ore points"),
					TEXT("FAstrosolMoonGeneratorInstance::LoadOres"),
					FString::Printf(TEXT("[%s] point '%s' is not depth:percent"), *Section, *Part));
				continue;
			}
			FCurvePoint Point;
			Point.Depth = FCString::Atof(*DepthText);
			Point.Percent = FCString::Atof(*PercentText);
			Ore.Points.Add(Point);
		}
		if (Ore.Points.Num() < 2)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonGenerator ore curve"),
				TEXT("FAstrosolMoonGeneratorInstance::LoadOres"),
				FString::Printf(TEXT("[%s] needs two curve points or more after expand"), *Section));
			continue;
		}
		Ores.Add(Ore);
	}
}


void FAstrosolMoonGeneratorInstance::Init(const FVoxelGeneratorInit& InitStruct)
{
	MaterialConfig = InitStruct.MaterialConfig;
	if (MaterialConfig != EVoxelMaterialConfig::MultiIndex && MaterialConfig != EVoxelMaterialConfig::RGB)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator material config"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(TEXT("MoonWorld material config is %d; MultiIndex is required for host rock and ore pockets"), static_cast<int32>(MaterialConfig)));
	}

	if (BaseHeight <= 0.f || HillAmplitude < 0.f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator init"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(TEXT("BaseHeight=%f HillAmplitude=%f Seed=%d"), BaseHeight, HillAmplitude, Seed));
	}

	const float OriginHills = SampleHills(0.f, 0.f);
	if (!FMath::IsFinite(OriginHills) || FMath::Abs(OriginHills) > HillAmplitude + KINDA_SMALL_NUMBER)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator hills"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(
				TEXT("Origin hills %.3f sit outside +/-HillAmplitude %.3f. GetValueRangeImpl would clip the generated band."),
				OriginHills,
				HillAmplitude));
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

	const float BedrockBottom = OriginHeight - static_cast<float>(ColumnDepth + BedrockThickness);
	if (BedrockBottom < -4090.f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator bedrock bounds"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(TEXT("Bedrock bottom Z=%.2f sits outside the octree world"), BedrockBottom));
	}

	const float RangeMinHeight = FMath::Max(static_cast<float>(BedrockThickness + 1), BaseHeight - HillAmplitude - MaxCraterDepth);
	const float RangeMaxHeight = BaseHeight + HillAmplitude + RimHeightMax;
	if (RangeMinHeight > RangeMaxHeight)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator height range"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(
				TEXT("MinHeight=%.2f MaxHeight=%.2f BaseHeight=%.2f HillAmplitude=%.2f MaxCraterDepth=%.2f RimHeightMax=%.2f"),
				RangeMinHeight,
				RangeMaxHeight,
				BaseHeight,
				HillAmplitude,
				MaxCraterDepth,
				RimHeightMax));
	}

	WorldLayout.Reset();
	const AVoxelWorld* VoxelWorld = InitStruct.World;
	const UWorld* World = VoxelWorld ? VoxelWorld->GetWorld() : nullptr;
	if (World && World->IsGameWorld())
	{
		WorldLayout = MakeShared<FAstrosolWorldLayout, ESPMode::ThreadSafe>(*this, VoxelWorld);
	}
}

void FAstrosolMoonGeneratorInstance::InitArea(const FVoxelIntBox& Bounds, int32 LOD)
{
	if (WorldLayout.IsValid())
	{
		WorldLayout->PrepareArea(Bounds, LOD);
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

int32 FAstrosolMoonGeneratorInstance::Hash3(int32 X, int32 Y, int32 Z) const
{
	return MixSeed(X * 374761393 + Y * 668265263 + Z * 1442695041);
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

float FAstrosolMoonGeneratorInstance::Hash3ToUnit(int32 X, int32 Y, int32 Z) const
{
	return static_cast<float>(Hash3(X, Y, Z) & 0xffff) / 65535.f;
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

float FAstrosolMoonGeneratorInstance::ValueNoiseContinuous(v_flt X, v_flt Y, float Period) const
{
	const float Used = FMath::Max(Period, 1.0f);
	const float Gx = static_cast<float>(X) / Used;
	const float Gy = static_cast<float>(Y) / Used;
	const int32 X0 = FMath::FloorToInt(Gx);
	const int32 Y0 = FMath::FloorToInt(Gy);
	const float Tx = Gx - static_cast<float>(X0);
	const float Ty = Gy - static_cast<float>(Y0);
	const float Sx = Tx * Tx * (3.f - 2.f * Tx);
	const float Sy = Ty * Ty * (3.f - 2.f * Ty);
	const float V00 = HashToUnit(X0, Y0);
	const float V10 = HashToUnit(X0 + 1, Y0);
	const float V01 = HashToUnit(X0, Y0 + 1);
	const float V11 = HashToUnit(X0 + 1, Y0 + 1);
	return FMath::Lerp(FMath::Lerp(V00, V10, Sx), FMath::Lerp(V01, V11, Sx), Sy);
}

float FAstrosolMoonGeneratorInstance::Noise3(int32 X, int32 Y, int32 Z, int32 Period) const
{
	const int32 Used = FMath::Max(Period, 1);
	const int32 X0 = FloorDiv(X, Used);
	const int32 Y0 = FloorDiv(Y, Used);
	const int32 Z0 = FloorDiv(Z, Used);
	const float Tx = static_cast<float>(PosMod(X, Used)) / static_cast<float>(Used);
	const float Ty = static_cast<float>(PosMod(Y, Used)) / static_cast<float>(Used);
	const float Tz = static_cast<float>(PosMod(Z, Used)) / static_cast<float>(Used);
	const float Sx = Tx * Tx * (3.f - 2.f * Tx);
	const float Sy = Ty * Ty * (3.f - 2.f * Ty);
	const float Sz = Tz * Tz * (3.f - 2.f * Tz);
	const float X00 = FMath::Lerp(Hash3ToUnit(X0, Y0, Z0), Hash3ToUnit(X0 + 1, Y0, Z0), Sx);
	const float X10 = FMath::Lerp(Hash3ToUnit(X0, Y0 + 1, Z0), Hash3ToUnit(X0 + 1, Y0 + 1, Z0), Sx);
	const float X01 = FMath::Lerp(Hash3ToUnit(X0, Y0, Z0 + 1), Hash3ToUnit(X0 + 1, Y0, Z0 + 1), Sx);
	const float X11 = FMath::Lerp(Hash3ToUnit(X0, Y0 + 1, Z0 + 1), Hash3ToUnit(X0 + 1, Y0 + 1, Z0 + 1), Sx);
	return FMath::Lerp(FMath::Lerp(X00, X10, Sy), FMath::Lerp(X01, X11, Sy), Sz);
}

float FAstrosolMoonGeneratorInstance::SampleHills(v_flt X, v_flt Y) const
{
	const float Phase = SeedPhase();
	// Two long rolls, one shorter roll so the plain is not a long flat, plus a little period-24 noise.
	// Weights sum to 1 so |hills| stays inside HillAmplitude and crater bowls stay readable.
	float N = FMath::Sin(X * 0.018f + Y * 0.010f + Phase) * 0.50f;
	N += FMath::Sin(X * -0.011f + Y * 0.021f + 1.3f + Phase) * 0.30f;
	N += FMath::Sin(X * 0.042f + Y * -0.036f + 2.6f + Phase) * 0.15f;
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

float FAstrosolMoonGeneratorInstance::ClimbWallRun(float Radius, float Depth, float RimH, float CurrentRun) const
{
	const float TanAngle = FMath::Tan(FMath::DegreesToRadians(CraterWallAngleDeg));
	const float NeedRun = (Depth + RimH) / FMath::Max(TanAngle, 0.001f);
	const float MaxRun = FMath::Max(Radius - 1.0f, 0.001f);
	return FMath::Clamp(FMath::Max(CurrentRun, NeedRun), 0.0f, MaxRun);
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

float FAstrosolMoonGeneratorInstance::Smooth01(float T) const
{
	const float Clamped = FMath::Clamp(T, 0.0f, 1.0f);
	return Clamped * Clamped * (3.0f - 2.0f * Clamped);
}

float FAstrosolMoonGeneratorInstance::HermiteDrop(float T, float P0, float M0, float P1, float M1) const
{
	const float Clamped = FMath::Clamp(T, 0.0f, 1.0f);
	const float T2 = Clamped * Clamped;
	const float T3 = T2 * Clamped;
	return (2.0f * T3 - 3.0f * T2 + 1.0f) * P0
		+ (T3 - 2.0f * T2 + Clamped) * M0
		+ (-2.0f * T3 + 3.0f * T2) * P1
		+ (T3 - T2) * M1;
}

float FAstrosolMoonGeneratorInstance::CraterJoinWidth(float WallRun, float FloorR, float RimW) const
{
	float Width = FMath::Min(1.6f, 0.22f * FMath::Max(WallRun, 0.0f));
	Width = FMath::Min(Width, 0.40f * FMath::Max(FloorR, 0.0f));
	Width = FMath::Min(Width, 0.40f * FMath::Max(WallRun, 0.0f));
	if (RimW > 0.0f)
	{
		Width = FMath::Min(Width, 0.40f * RimW);
	}
	return FMath::Max(Width, 0.0f);
}

float FAstrosolMoonGeneratorInstance::CraterAngleWave(int32 Hash, float Dx, float Dy, int32 Harmonic, int32 Salt) const
{
	const float DistSq = Dx * Dx + Dy * Dy;
	if (DistSq < 0.0001f || Harmonic <= 0)
	{
		return 0.0f;
	}

	const float Dist = FMath::Sqrt(DistSq);
	const float CosA = Dx / Dist;
	const float SinA = Dy / Dist;
	const float Phase = HashUnit(Mix(Hash ^ Salt)) * UE_TWO_PI;
	float CosN = 1.0f;
	float SinN = 0.0f;
	for (int32 Step = 0; Step < Harmonic; ++Step)
	{
		const float NextCos = CosN * CosA - SinN * SinA;
		SinN = SinN * CosA + CosN * SinA;
		CosN = NextCos;
	}
	return CosN * FMath::Cos(Phase) + SinN * FMath::Sin(Phase);
}

float FAstrosolMoonGeneratorInstance::CraterLocalRadius(float Radius, int32 Hash, float Dx, float Dy) const
{
	const float Wave = 0.034f * CraterAngleWave(Hash, Dx, Dy, 3, 0x51A7)
		+ 0.018f * CraterAngleWave(Hash, Dx, Dy, 7, 0x2C19);
	return Radius * (1.0f + Wave);
}

float FAstrosolMoonGeneratorInstance::CraterLocalRimHeight(float RimH, int32 Hash, float Dx, float Dy) const
{
	if (RimH <= 0.0f)
	{
		return 0.0f;
	}

	const float Wave = 0.11f * CraterAngleWave(Hash, Dx, Dy, 4, 0x73E1)
		+ 0.05f * CraterAngleWave(Hash, Dx, Dy, 9, 0x19B3);
	return FMath::Clamp(RimH * (1.0f + Wave), 0.0f, RimHeightMax);
}

float FAstrosolMoonGeneratorInstance::CraterWallRelief(
	float Dist,
	float FloorR,
	float WallRun,
	float BlendW,
	int32 Hash,
	float Depth,
	float RimH) const
{
	const float Inner = FloorR + BlendW;
	const float Outer = FloorR + WallRun - BlendW;
	const float Span = Outer - Inner;
	if (Span <= 0.35f || Dist <= Inner || Dist >= Outer)
	{
		return 0.0f;
	}

	const float ReliefT = (Dist - Inner) / Span;
	float Envelope = 1.0f;
	if (ReliefT < 0.16f)
	{
		Envelope = Smooth01(ReliefT / 0.16f);
	}
	else if (ReliefT > 0.84f)
	{
		Envelope = Smooth01((1.0f - ReliefT) / 0.16f);
	}

	const int32 StepHash = Mix(Hash ^ 0x4F21);
	const int32 Steps = 2 + PosMod(StepHash, 3);
	const float PhaseA = HashUnit(Mix(Hash ^ 0x61C3)) * UE_TWO_PI;
	const float PhaseB = HashUnit(Mix(Hash ^ 0x17AD)) * UE_TWO_PI;
	float Wave = FMath::Sin(static_cast<float>(Steps) * UE_TWO_PI * ReliefT + PhaseA);
	Wave += 0.42f * FMath::Sin(static_cast<float>(Steps + 1) * UE_TWO_PI * ReliefT + PhaseB);

	float Slump = 0.0f;
	const int32 SlumpCount = 1 + PosMod(Mix(Hash ^ 0x0B77), 2);
	for (int32 Index = 0; Index < SlumpCount; ++Index)
	{
		const int32 SlumpHash = Mix(Hash ^ (0x3301 + Index * 97));
		const float Center = 0.22f + 0.56f * HashUnit(SlumpHash);
		const float Width = 0.11f + 0.07f * HashUnit(Mix(SlumpHash ^ 0x51));
		const float Offset = (ReliefT - Center) / FMath::Max(Width, 0.04f);
		Slump += FMath::Exp(-Offset * Offset);
	}

	const float WallSlope = (Depth + RimH) / FMath::Max(WallRun, 0.001f);
	const float SlopeBudget = FMath::Max(WalkableFloorTan - WallSlope, 0.0f) * 0.82f;
	const float WaveDeriv = (static_cast<float>(Steps) + 0.42f * static_cast<float>(Steps + 1)) * UE_TWO_PI;
	const float EnvelopeDeriv = 1.0f / 0.16f;
	const float MaxReliefDeriv = Envelope * WaveDeriv + EnvelopeDeriv * 1.42f;
	const float DistDeriv = MaxReliefDeriv / Span;
	float Amp = 0.055f * Depth;
	if (DistDeriv > 0.0001f && Amp * DistDeriv > SlopeBudget)
	{
		Amp = SlopeBudget / DistDeriv;
	}
	if (Amp <= 0.0f)
	{
		return 0.0f;
	}

	return Envelope * Amp * (Wave + 0.55f * Slump);
}

float FAstrosolMoonGeneratorInstance::SampleCraterDrop(
	float Dist,
	float FloorR,
	float Radius,
	float WallRun,
	float Depth,
	float RimH,
	float RimW,
	int32 Hash,
	float Dx,
	float Dy,
	bool bShape) const
{
	if (Radius <= 0.0f || WallRun <= 0.0f || FloorR < 0.0f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator crater profile"),
			TEXT("FAstrosolMoonGeneratorInstance::SampleCraterDrop"),
			FString::Printf(
				TEXT("Crater profile is unusable. Radius=%.2f FloorR=%.2f WallRun=%.2f Hash=%d"),
				Radius,
				FloorR,
				WallRun,
				Hash));
		return 0.0f;
	}

	float LocalRadius = Radius;
	float LocalRimH = RimH;
	float LocalWallRun = WallRun;
	if (bShape)
	{
		LocalRadius = CraterLocalRadius(Radius, Hash, Dx, Dy);
		LocalRimH = CraterLocalRimHeight(RimH, Hash, Dx, Dy);
		const float TanAngle = FMath::Tan(FMath::DegreesToRadians(CraterWallAngleDeg));
		const float NeedRun = (Depth + LocalRimH) / FMath::Max(TanAngle, 0.001f);
		const float MinRadius = FloorR + NeedRun;
		if (LocalRadius < MinRadius)
		{
			LocalRadius = MinRadius;
		}
		LocalWallRun = FMath::Max(LocalRadius - FloorR, 0.001f);
		const float MaxRimForClimb = LocalWallRun * TanAngle - Depth;
		LocalRimH = FMath::Clamp(LocalRimH, 0.0f, FMath::Max(MaxRimForClimb, 0.0f));
		LocalRimH = FMath::Min(LocalRimH, RimHeightMax);
	}

	const float BlendW = CraterJoinWidth(LocalWallRun, FloorR, RimW);
	const float WallSlope = (-LocalRimH - Depth) / FMath::Max(LocalWallRun, 0.001f);
	auto WallDropAt = [&](float AtDist) -> float
	{
		const float Blend = (AtDist - FloorR) / FMath::Max(LocalWallRun, 0.001f);
		return FMath::Lerp(Depth, -LocalRimH, FMath::Clamp(Blend, 0.0f, 1.0f));
	};

	if (BlendW < 0.08f)
	{
		if (Dist <= FloorR)
		{
			return Depth;
		}
		if (Dist <= LocalRadius)
		{
			float Drop = WallDropAt(Dist);
			if (bShape)
			{
				Drop += CraterWallRelief(Dist, FloorR, LocalWallRun, 0.0f, Hash, Depth, LocalRimH);
			}
			return Drop;
		}
		if (RimW <= 0.0f || Dist >= LocalRadius + RimW)
		{
			return 0.0f;
		}
		return OuterRimDrop(Dist, LocalRadius, RimW, LocalRimH);
	}

	if (Dist <= FloorR - BlendW)
	{
		return Depth;
	}

	if (Dist < FloorR + BlendW)
	{
		const float Span = 2.0f * BlendW;
		const float T = (Dist - (FloorR - BlendW)) / Span;
		const float P1 = WallDropAt(FloorR + BlendW);
		return HermiteDrop(T, Depth, 0.0f, P1, WallSlope * Span);
	}

	if (Dist <= LocalRadius - BlendW)
	{
		float Drop = WallDropAt(Dist);
		if (bShape)
		{
			Drop += CraterWallRelief(Dist, FloorR, LocalWallRun, BlendW, Hash, Depth, LocalRimH);
		}
		return Drop;
	}

	if (Dist < LocalRadius + BlendW)
	{
		const float Span = 2.0f * BlendW;
		const float T = (Dist - (LocalRadius - BlendW)) / Span;
		const float P0 = WallDropAt(LocalRadius - BlendW);
		float P1 = 0.0f;
		float OuterSlope = 0.0f;
		if (RimW > 0.0f && LocalRimH > 0.0f)
		{
			P1 = OuterRimDrop(LocalRadius + BlendW, LocalRadius, RimW, LocalRimH);
			const float Outward = BlendW / RimW;
			const float DOuter = 6.0f * Outward * (1.0f - Outward);
			OuterSlope = LocalRimH * DOuter / RimW;
		}
		return HermiteDrop(T, P0, WallSlope * Span, P1, OuterSlope * Span);
	}

	if (RimW <= 0.0f || Dist >= LocalRadius + RimW)
	{
		return 0.0f;
	}
	return OuterRimDrop(Dist, LocalRadius, RimW, LocalRimH);
}

bool FAstrosolMoonGeneratorInstance::IceBowlRadii(float Radius, float& FloorR, float& WallRun) const
{
	FloorR = 0.0f;
	WallRun = 0.0f;
	if (Radius <= 0.0f)
	{
		return false;
	}

	const float Depth = CraterDepth(Radius);
	const float RimH = RimHeight(Radius);
	const bool bBasin = Tiers[6].bBasin
		&& Radius + 0.01f >= static_cast<float>(Tiers[6].RadiusMin);
	if (bBasin)
	{
		WallRun = ClimbWallRun(
			Radius,
			Depth,
			RimH,
			static_cast<float>(FMath::Clamp(Tiers[6].BasinRim, 0, FMath::RoundToInt(Radius))));
	}
	else
	{
		const float Fraction = FMath::Lerp(0.50f, 10.0f / 90.0f, FMath::Clamp((Radius - 4.0f) / (22.0f - 4.0f), 0.0f, 1.0f));
		WallRun = ClimbWallRun(
			Radius,
			Depth,
			RimH,
			FMath::Clamp(Radius * Fraction, 0.0f, FMath::Max(Radius - 0.001f, 0.0f)));
	}

	FloorR = FMath::Max(Radius - WallRun, 0.0f);
	return FloorR > 0.0f && WallRun > 0.0f;
}

// PROTECTED FIX: crater floor ice. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Ice is a noisy blotch on the lowest shaded +Y floor and stops at the floor-to-wall join.
// Earlier versions put ice on the walls and rim or drew a squared pad. Keep the wall and
// rim bare.
float FAstrosolMoonGeneratorInstance::IceCoverOnBowl(
	float Radius,
	float Dx,
	float Dy,
	bool bOnFloor,
	bool bOnWall,
	int32 Hash) const
{
	if (Radius < IceMinRadius || IceVolumeFraction <= 0.0f || (!bOnFloor && !bOnWall))
	{
		return 0.0f;
	}

	float FloorR = 0.0f;
	float WallRun = 0.0f;
	if (!IceBowlRadii(Radius, FloorR, WallRun))
	{
		static bool bLoggedIceSheet = false;
		if (!bLoggedIceSheet)
		{
			bLoggedIceSheet = true;
			AstrosolLogFailure(
				TEXT("AstrosolMoonGenerator ice sheet"),
				TEXT("FAstrosolMoonGeneratorInstance::IceCoverOnBowl"),
				FString::Printf(
					TEXT("Crater ice geometry was incomplete at radius %.2f (floor %.2f, wall run %.2f). That bowl stored no ice."),
					Radius,
					FloorR,
					WallRun));
		}
		return 0.0f;
	}

	const float DistSq = Dx * Dx + Dy * Dy;
	if (!FMath::IsFinite(DistSq) || !FMath::IsFinite(Dx) || !FMath::IsFinite(Dy))
	{
		static bool bLoggedIceFinite = false;
		if (!bLoggedIceFinite)
		{
			bLoggedIceFinite = true;
			AstrosolLogFailure(
				TEXT("AstrosolMoonGenerator ice blotch"),
				TEXT("FAstrosolMoonGeneratorInstance::IceCoverOnBowl"),
				FString::Printf(TEXT("Ice blotch sample was not finite at crater radius %.2f (Dx %.3f, Dy %.3f)."), Radius, Dx, Dy));
		}
		return 0.0f;
	}
	const float Dist = FMath::Sqrt(DistSq);
	if (Dist > Radius)
	{
		return 0.0f;
	}

	// Ice stays on the lowest floor and the rounded floor-to-wall join.
	// The climbing wall and the rim stay bare.
	const float RimH = RimHeight(Radius);
	const float RimW = RimWidth(Radius, RimH);
	const float BlendW = CraterJoinWidth(WallRun, FloorR, RimW);
	const float FloorJoinR = FloorR + BlendW;
	constexpr float JoinBlendM = 1.0f;
	if (FloorJoinR <= 0.0f || Dist > FloorJoinR)
	{
		return 0.0f;
	}

	// Blotch area aims at ice_volume_fraction of the carved bowl, sitting on the
	// shaded +Y floor so the crater bottom is a patch, not a half-band.
	const float TargetArea = IceVolumeFraction * UE_PI * Radius * Radius;
	const float FitR = FMath::Sqrt(FMath::Max(TargetArea / UE_PI, 0.0f));
	const float MaxFitR = FMath::Max(FloorJoinR - 0.05f, 0.05f);
	float Ax = FitR;
	float Ay = FitR;
	if (FitR > MaxFitR)
	{
		Ay = MaxFitR;
		Ax = TargetArea / FMath::Max(UE_PI * Ay, 0.001f);
		const float MaxAx = FMath::Sqrt(FMath::Max(FloorJoinR * FloorJoinR, 0.0f));
		Ax = FMath::Min(Ax, MaxAx);
	}

	if (Ax <= 0.05f || Ay <= 0.05f)
	{
		static bool bLoggedIceSplotch = false;
		if (!bLoggedIceSplotch)
		{
			bLoggedIceSplotch = true;
			AstrosolLogFailure(
				TEXT("AstrosolMoonGenerator ice splotch"),
				TEXT("FAstrosolMoonGeneratorInstance::IceCoverOnBowl"),
				FString::Printf(
					TEXT("Shaded ice floor blotch came out Ax %.3f m Ay %.3f m at crater radius %.2f with ice_volume_fraction %.3f."),
					Ax,
					Ay,
					Radius,
					IceVolumeFraction));
		}
		return 0.0f;
	}

	// Sit the blotch on the lowest shaded +Y floor, against the rounded join.
	const float Cy = FMath::Clamp(FloorJoinR - Ay, 0.0f, FloorJoinR);

	// Continuous crater-local noise so the blotch edge does not stair-step on the 1 m grid
	// and the crater bottom does not read as a squared pad.
	const float BlotchT = FMath::Max(FMath::Min(Ax, Ay), 1.0f);
	const float NoiseX = Dx + HashUnit(Mix(Hash ^ 0x51ed)) * 48.0f;
	const float NoiseY = Dy + HashUnit(Mix(Hash ^ 0x2c19)) * 48.0f;
	const float WarpPeriod = FMath::Max(1.6f, BlotchT * 0.42f);
	const float LobePeriod = FMath::Max(1.8f, BlotchT * 0.70f);
	const float BitePeriod = FMath::Max(1.2f, BlotchT * 0.28f);
	const float WarpAmp = FMath::Max(BlotchT * 0.38f, 0.55f);
	const float WarpX = (ValueNoiseContinuous(NoiseX + 13.0f, NoiseY - 9.0f, WarpPeriod) - 0.5f) * 2.0f * WarpAmp;
	const float WarpY = (ValueNoiseContinuous(NoiseX - 5.0f, NoiseY + 17.0f, WarpPeriod) - 0.5f) * 2.0f * WarpAmp;
	const float Lobe = (ValueNoiseContinuous(NoiseX + 29.0f, NoiseY + 3.0f, LobePeriod) - 0.5f) * 0.62f;
	const float Bite = (ValueNoiseContinuous(NoiseX - 7.0f, NoiseY + 23.0f, BitePeriod) - 0.5f) * 0.48f;
	const float JoinWarp = (ValueNoiseContinuous(NoiseX - 21.0f, NoiseY - 11.0f, LobePeriod) - 0.5f) * 2.0f * FMath::Max(BlendW, 0.45f);

	const float Wx = Dx + WarpX;
	const float Wy = Dy + WarpY;
	const float LocalAx = FMath::Max(Ax * (1.0f + Lobe * 0.28f + Bite * 0.16f), 0.05f);
	const float LocalAy = FMath::Max(Ay * (1.0f + Lobe * 0.24f - Bite * 0.12f), 0.05f);
	const float Ex = Wx / LocalAx;
	const float Ey = (Wy - Cy) / LocalAy;
	const float Ell = FMath::Sqrt(Ex * Ex + Ey * Ey);
	const float InsideEll = (1.0f - Ell) * FMath::Min(LocalAx, LocalAy);

	// Outer ice follows the rounded join. Noise may bite inward; it may not climb the wall.
	const float LocalJoinR = FMath::Clamp(FloorJoinR + FMath::Min(JoinWarp, 0.0f), FloorR, FloorJoinR);
	const float InsideFloor = LocalJoinR - Dist;
	const float Inside = FMath::Min(InsideEll, InsideFloor);

	// One voxel is one meter. Cover eases inward from the blotch edge and stays off the wall.
	return Smooth01(Inside / JoinBlendM);
}

FAstrosolMoonGeneratorInstance::FCraterHit FAstrosolMoonGeneratorInstance::CombineHits(const FCraterHit& A, const FCraterHit& B) const
{
	FCraterHit Out;
	Out.IceCover = FMath::Max(A.IceCover, B.IceCover);
	Out.bIce = Out.IceCover > 0.0f;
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

FAstrosolMoonGeneratorInstance::FCraterDef FAstrosolMoonGeneratorInstance::MakeCraterDef(int32 TierIndex, int32 CellX, int32 CellY) const
{
	FCraterDef Def;
	Def.TierIndex = TierIndex;
	Def.CellX = CellX;
	Def.CellY = CellY;
	if (TierIndex < 0 || TierIndex >= 7)
	{
		return Def;
	}

	const FCraterTier& Tier = Tiers[TierIndex];
	if (Tier.Cell <= 0)
	{
		return Def;
	}

	const int32 Hash = Hash2(CellX + Tier.Salt, CellY - Tier.Salt);
	const int32 Span = Tier.RadiusMax - Tier.RadiusMin + 1;
	const int32 RadiusI = Tier.RadiusMin + PosMod(Hash >> 3, Span);
	if (RadiusI <= 0)
	{
		return Def;
	}

	Def.bGeometry = true;
	Def.Hash = Hash;
	Def.Radius = static_cast<float>(RadiusI);
	Def.Cx = static_cast<float>(CellX * Tier.Cell + PosMod(Hash >> 9, Tier.Cell));
	Def.Cy = static_cast<float>(CellY * Tier.Cell + PosMod(Hash >> 17, Tier.Cell));
	return Def;
}

FAstrosolMoonGeneratorInstance::FCraterDef FAstrosolMoonGeneratorInstance::ReadCraterDef(int32 TierIndex, int32 CellX, int32 CellY) const
{
	const FIntVector Key(CellX, CellY, TierIndex);
	{
		FReadScopeLock ReadLock(CraterDefLock);
		if (const FCraterDef* Cached = CraterDefCache.Find(Key))
		{
			return *Cached;
		}
	}

	const FCraterDef Made = MakeCraterDef(TierIndex, CellX, CellY);
	FWriteScopeLock WriteLock(CraterDefLock);
	if (const FCraterDef* Cached = CraterDefCache.Find(Key))
	{
		return *Cached;
	}
	CraterDefCache.Add(Key, Made);
	if (!CraterDefCache.Contains(Key))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator crater def cache"),
			TEXT("FAstrosolMoonGeneratorInstance::ReadCraterDef"),
			FString::Printf(TEXT("Could not store crater def tier %d cell %d,%d"), TierIndex, CellX, CellY));
	}
	return Made;
}

float FAstrosolMoonGeneratorInstance::CraterFloorRadius(const FCraterDef& Def) const
{
	if (!Def.bGeometry || Def.TierIndex < 0 || Def.TierIndex >= 7)
	{
		return 0.0f;
	}

	const FCraterTier& Tier = Tiers[Def.TierIndex];
	const float Depth = CraterDepth(Def.Radius);
	const float RimH = RimHeight(Def.Radius);
	if (Tier.bBasin)
	{
		const float Inner = ClimbWallRun(
			Def.Radius,
			Depth,
			RimH,
			static_cast<float>(FMath::Clamp(Tier.BasinRim, 0, FMath::RoundToInt(Def.Radius))));
		return FMath::Max(Def.Radius - Inner, 0.0f);
	}

	const float Fraction = FMath::Lerp(0.50f, 10.0f / 90.0f, FMath::Clamp((Def.Radius - 4.0f) / (22.0f - 4.0f), 0.0f, 1.0f));
	const float WallRun = ClimbWallRun(
		Def.Radius,
		Depth,
		RimH,
		FMath::Clamp(Def.Radius * Fraction, 0.0f, FMath::Max(Def.Radius - 0.001f, 0.0f)));
	return FMath::Max(Def.Radius - WallRun, 0.0f);
}

bool FAstrosolMoonGeneratorInstance::CratersOverlap(const FCraterDef& A, const FCraterDef& B) const
{
	if (!A.bGeometry || !B.bGeometry)
	{
		return false;
	}
	const float Dx = A.Cx - B.Cx;
	const float Dy = A.Cy - B.Cy;
	const float Limit = A.Radius + B.Radius;
	return Dx * Dx + Dy * Dy < Limit * Limit;
}

bool FAstrosolMoonGeneratorInstance::CraterBeats(const FCraterDef& Winner, const FCraterDef& Loser) const
{
	if (Winner.Radius > Loser.Radius)
	{
		return true;
	}
	if (Winner.Radius < Loser.Radius)
	{
		return false;
	}
	if (Winner.Hash != Loser.Hash)
	{
		return Winner.Hash > Loser.Hash;
	}
	return Winner.TierIndex > Loser.TierIndex;
}

bool FAstrosolMoonGeneratorInstance::NestedMicroOrSmallAllowed(const FCraterDef& Small, const FCraterDef& Large) const
{
	if (Small.TierIndex > 1 || Large.TierIndex < 4)
	{
		return false;
	}
	const float Dx = Small.Cx - Large.Cx;
	const float Dy = Small.Cy - Large.Cy;
	return Dx * Dx + Dy * Dy <= Large.Radius * Large.Radius;
}

float FAstrosolMoonGeneratorInstance::MicroSmallRarityScale(const FCraterDef& Def) const
{
	float Scale = 1.0f;
	for (int32 LargeIndex = 4; LargeIndex < 7; ++LargeIndex)
	{
		const FCraterTier& LargeTier = Tiers[LargeIndex];
		if (LargeTier.Cell <= 0)
		{
			continue;
		}

		const int32 Reach = FMath::CeilToInt((Def.Radius + static_cast<float>(LargeTier.RadiusMax)) / static_cast<float>(LargeTier.Cell)) + 1;
		const int32 CellX = FloorDiv(FMath::FloorToInt(Def.Cx), LargeTier.Cell);
		const int32 CellY = FloorDiv(FMath::FloorToInt(Def.Cy), LargeTier.Cell);
		for (int32 DyCell = -Reach; DyCell <= Reach; ++DyCell)
		{
			for (int32 DxCell = -Reach; DxCell <= Reach; ++DxCell)
			{
				const FCraterDef Large = ReadCraterDef(LargeIndex, CellX + DxCell, CellY + DyCell);
				if (!Large.bGeometry || !CraterAccepted(LargeIndex, Large.CellX, Large.CellY))
				{
					continue;
				}

				const float Dx = Def.Cx - Large.Cx;
				const float Dy = Def.Cy - Large.Cy;
				const float DistSq = Dx * Dx + Dy * Dy;
				if (DistSq > Large.Radius * Large.Radius)
				{
					continue;
				}

				const float FloorR = CraterFloorRadius(Large);
				if (DistSq <= FloorR * FloorR)
				{
					Scale = FMath::Min(Scale, CraterInternalRarity);
				}
				else
				{
					Scale = FMath::Min(Scale, CraterWallRarity);
				}
			}
		}
	}
	return Scale;
}

bool FAstrosolMoonGeneratorInstance::CraterAccepted(int32 TierIndex, int32 CellX, int32 CellY) const
{
	const FIntVector Key(CellX, CellY, TierIndex);
	{
		FReadScopeLock ReadLock(CraterAcceptLock);
		if (const uint8* Cached = CraterAcceptCache.Find(Key))
		{
			if (*Cached == 1 || *Cached == 3)
			{
				return true;
			}
			if (*Cached == 2)
			{
				return false;
			}
		}
	}

	const FCraterDef Def = ReadCraterDef(TierIndex, CellX, CellY);
	if (!Def.bGeometry)
	{
		FWriteScopeLock WriteLock(CraterAcceptLock);
		CraterAcceptCache.Add(Key, 2);
		return false;
	}

	const FCraterTier& Tier = Tiers[TierIndex];
	if (static_cast<float>(PosMod(Def.Hash, 1000)) / 1000.0f >= Tier.Rarity)
	{
		FWriteScopeLock WriteLock(CraterAcceptLock);
		CraterAcceptCache.Add(Key, 2);
		return false;
	}

	float Rarity = Tier.Rarity;
	if (TierIndex <= 1)
	{
		Rarity *= MicroSmallRarityScale(Def);
	}
	if (static_cast<float>(PosMod(Def.Hash, 1000)) / 1000.0f >= Rarity)
	{
		FWriteScopeLock WriteLock(CraterAcceptLock);
		CraterAcceptCache.Add(Key, 2);
		return false;
	}

	{
		FWriteScopeLock WriteLock(CraterAcceptLock);
		if (const uint8* Cached = CraterAcceptCache.Find(Key))
		{
			if (*Cached == 1)
			{
				return true;
			}
			if (*Cached == 2)
			{
				return false;
			}
		}
		CraterAcceptCache.Add(Key, 3);
	}

	bool bAccepted = true;
	for (int32 OtherIndex = 0; OtherIndex < 7 && bAccepted; ++OtherIndex)
	{
		const FCraterTier& OtherTier = Tiers[OtherIndex];
		if (OtherTier.Cell <= 0)
		{
			continue;
		}

		const int32 Reach = FMath::CeilToInt((Def.Radius + static_cast<float>(OtherTier.RadiusMax)) / static_cast<float>(OtherTier.Cell)) + 1;
		const int32 OtherCellX = FloorDiv(FMath::FloorToInt(Def.Cx), OtherTier.Cell);
		const int32 OtherCellY = FloorDiv(FMath::FloorToInt(Def.Cy), OtherTier.Cell);
		for (int32 DyCell = -Reach; DyCell <= Reach && bAccepted; ++DyCell)
		{
			for (int32 DxCell = -Reach; DxCell <= Reach && bAccepted; ++DxCell)
			{
				if (OtherIndex == TierIndex && DxCell == 0 && DyCell == 0)
				{
					continue;
				}

				const FCraterDef Other = ReadCraterDef(OtherIndex, OtherCellX + DxCell, OtherCellY + DyCell);
				if (!Other.bGeometry || !CratersOverlap(Def, Other))
				{
					continue;
				}

				const bool bNested = NestedMicroOrSmallAllowed(Def, Other) || NestedMicroOrSmallAllowed(Other, Def);
				if (bNested)
				{
					continue;
				}

				if (!CraterBeats(Other, Def))
				{
					continue;
				}

				if (CraterAccepted(OtherIndex, Other.CellX, Other.CellY))
				{
					bAccepted = false;
				}
			}
		}
	}

	FWriteScopeLock WriteLock(CraterAcceptLock);
	CraterAcceptCache.Add(Key, bAccepted ? 1 : 2);
	if (!CraterAcceptCache.Contains(Key))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator crater accept cache"),
			TEXT("FAstrosolMoonGeneratorInstance::CraterAccepted"),
			FString::Printf(TEXT("Could not store crater accept tier %d cell %d,%d"), TierIndex, CellX, CellY));
	}
	return bAccepted;
}

FAstrosolMoonGeneratorInstance::FColumnCacheKey FAstrosolMoonGeneratorInstance::MakeColumnCacheKey(v_flt X, v_flt Y)
{
	FColumnCacheKey Key;
	const double CanonX = (X == 0.0) ? 0.0 : static_cast<double>(X);
	const double CanonY = (Y == 0.0) ? 0.0 : static_cast<double>(Y);
	FMemory::Memcpy(&Key.XBits, &CanonX, sizeof(Key.XBits));
	FMemory::Memcpy(&Key.YBits, &CanonY, sizeof(Key.YBits));
	return Key;
}

void FAstrosolMoonGeneratorInstance::GatherAcceptedCraters(
	v_flt MinX,
	v_flt MinY,
	v_flt MaxX,
	v_flt MaxY,
	TSet<FIntVector>& OutCraters) const
{
	OutCraters.Reset();
	const int32 FloorMinX = FMath::FloorToInt(FMath::Min(MinX, MaxX));
	const int32 FloorMaxX = FMath::FloorToInt(FMath::Max(MinX, MaxX));
	const int32 FloorMinY = FMath::FloorToInt(FMath::Min(MinY, MaxY));
	const int32 FloorMaxY = FMath::FloorToInt(FMath::Max(MinY, MaxY));
	for (int32 TierIndex = 0; TierIndex < 7; ++TierIndex)
	{
		const FCraterTier& Tier = Tiers[TierIndex];
		if (Tier.Cell <= 0)
		{
			continue;
		}

		const int32 CellMinX = FloorDiv(FloorMinX, Tier.Cell) - 1;
		const int32 CellMaxX = FloorDiv(FloorMaxX, Tier.Cell) + 1;
		const int32 CellMinY = FloorDiv(FloorMinY, Tier.Cell) - 1;
		const int32 CellMaxY = FloorDiv(FloorMaxY, Tier.Cell) + 1;
		for (int32 CellY = CellMinY; CellY <= CellMaxY; ++CellY)
		{
			for (int32 CellX = CellMinX; CellX <= CellMaxX; ++CellX)
			{
				if (!CraterAccepted(TierIndex, CellX, CellY))
				{
					continue;
				}
				OutCraters.Add(FIntVector(CellX, CellY, TierIndex));
			}
		}
	}
}

FAstrosolMoonGeneratorInstance::FCraterHit FAstrosolMoonGeneratorInstance::SampleAcceptedCrater(
	v_flt X,
	v_flt Y,
	const FCraterDef& Crater,
	const FCraterTier& Tier) const
{
	FCraterHit Hit;
	const float Radius = Crater.Radius;
	const float CenterX = Crater.Cx;
	const float CenterY = Crater.Cy;
	const float Dx = X - CenterX;
	const float Dy = Y - CenterY;
	const float DistSq = Dx * Dx + Dy * Dy;
	const float Depth = CraterDepth(Radius);
	const float RimH = RimHeight(Radius);
	const float RimW = RimWidth(Radius, RimH);
	const bool bShape = Tier.Index >= 3;
	const float Limit = (bShape ? Radius * 1.06f : Radius) + RimW;
	if (DistSq >= Limit * Limit)
	{
		return Hit;
	}

	const float Dist = FMath::Sqrt(DistSq);
	Hit.bCovered = true;
	const float FloorR = CraterFloorRadius(Crater);
	if (FloorR < 0.0f || FloorR > Radius)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator crater floor"),
			TEXT("FAstrosolMoonGeneratorInstance::SampleAcceptedCrater"),
			FString::Printf(
				TEXT("Floor radius is outside the crater. Tier=%d Hash=%d Radius=%.2f FloorR=%.2f"),
				Tier.Index,
				Crater.Hash,
				Radius,
				FloorR));
		Hit.bCovered = false;
		return Hit;
	}
	const float WallRun = FMath::Max(Radius - FloorR, 0.001f);
	float CrestR = Radius;
	if (bShape)
	{
		CrestR = CraterLocalRadius(Radius, Crater.Hash, Dx, Dy);
		const float LocalRimH = CraterLocalRimHeight(RimH, Crater.Hash, Dx, Dy);
		const float TanAngle = FMath::Tan(FMath::DegreesToRadians(CraterWallAngleDeg));
		const float NeedRun = (Depth + LocalRimH) / FMath::Max(TanAngle, 0.001f);
		CrestR = FMath::Max(CrestR, FloorR + NeedRun);
	}

	Hit.Drop = SampleCraterDrop(
		Dist,
		FloorR,
		Radius,
		WallRun,
		Depth,
		RimH,
		RimW,
		Crater.Hash,
		Dx,
		Dy,
		bShape);

	const bool bOnFloor = Dist <= FloorR;
	const bool bOnWall = !bOnFloor && Dist <= CrestR;
	Hit.IceCover = IceCoverOnBowl(Radius, Dx, Dy, bOnFloor, bOnWall, Crater.Hash);
	Hit.bIce = Hit.IceCover > 0.0f;
	return Hit;
}

FAstrosolMoonGeneratorInstance::FCraterHit FAstrosolMoonGeneratorInstance::SampleTier(
	v_flt X,
	v_flt Y,
	const FCraterTier& Tier,
	const TSet<FIntVector>* Gathered) const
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
			if (Gathered)
			{
				if (!Gathered->Contains(FIntVector(CxCell, CyCell, Tier.Index)))
				{
					continue;
				}
			}
			else if (!CraterAccepted(Tier.Index, CxCell, CyCell))
			{
				continue;
			}

			const FCraterDef Crater = ReadCraterDef(Tier.Index, CxCell, CyCell);
			const FCraterHit Hit = SampleAcceptedCrater(X, Y, Crater, Tier);
			if (!Hit.bCovered)
			{
				continue;
			}
			Best = CombineHits(Best, Hit);
		}
	}
	return Best;
}

FAstrosolMoonGeneratorInstance::FColumnSample FAstrosolMoonGeneratorInstance::SampleColumnUncached(
	v_flt X,
	v_flt Y,
	const TSet<FIntVector>* Gathered) const
{
	FCraterHit Small;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Small = CombineHits(Small, SampleTier(X, Y, Tiers[Index], Gathered));
	}

	FCraterHit Large;
	for (int32 Index = 4; Index < 7; ++Index)
	{
		Large = CombineHits(Large, SampleTier(X, Y, Tiers[Index], Gathered));
	}

	const float Drop = Large.Drop + Small.Drop;
	const float Raw = BaseHeight + SampleHills(X, Y) - Drop;
	const float FloorZ = static_cast<float>(BedrockThickness + 1);
	FColumnSample Sample;
	Sample.Height = FMath::Max(FloorZ, Raw);
	Sample.IceCover = FMath::Max(Small.IceCover, Large.IceCover);
	Sample.bIce = Sample.IceCover > 0.0f;
	return Sample;
}

// PROTECTED FIX: cached terrain columns. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Recomputing height, craters, and ice for every voxel made terrain generation far too
// slow. Keep reusing the finished column for each X and Y.
FAstrosolMoonGeneratorInstance::FColumnSample FAstrosolMoonGeneratorInstance::CachedColumn(
	v_flt X,
	v_flt Y,
	const TSet<FIntVector>* Gathered) const
{
	const FColumnCacheKey Key = MakeColumnCacheKey(X, Y);
	{
		FReadScopeLock ReadLock(ColumnCacheLock);
		if (const FColumnSample* Cached = ColumnCache.Find(Key))
		{
			return *Cached;
		}
	}

	FColumnSample Sample = SampleColumnUncached(X, Y, Gathered);
	if (!FMath::IsFinite(Sample.Height) || !FMath::IsFinite(Sample.IceCover))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator column cache"),
			TEXT("FAstrosolMoonGeneratorInstance::CachedColumn"),
			FString::Printf(
				TEXT("Column sample at X=%.6f Y=%.6f was not finite. Height=%.6f IceCover=%.6f"),
				static_cast<double>(X),
				static_cast<double>(Y),
				Sample.Height,
				Sample.IceCover));
		return Sample;
	}

	FWriteScopeLock WriteLock(ColumnCacheLock);
	if (const FColumnSample* Cached = ColumnCache.Find(Key))
	{
		return *Cached;
	}
	ColumnCache.Add(Key, Sample);
	if (!ColumnCache.Contains(Key))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator column cache"),
			TEXT("FAstrosolMoonGeneratorInstance::CachedColumn"),
			FString::Printf(
				TEXT("Could not store column at X=%.6f Y=%.6f Height=%.6f"),
				static_cast<double>(X),
				static_cast<double>(Y),
				Sample.Height));
	}
	return Sample;
}

FAstrosolMoonGeneratorInstance::FColumnSample FAstrosolMoonGeneratorInstance::SampleColumn(v_flt X, v_flt Y) const
{
	return CachedColumn(X, Y, nullptr);
}

float FAstrosolMoonGeneratorInstance::SampleHeightUncached(v_flt X, v_flt Y) const
{
	return SampleColumnUncached(X, Y, nullptr).Height;
}

float FAstrosolMoonGeneratorInstance::SampleIceCoverUncached(v_flt X, v_flt Y, const FHeightArea* Area) const
{
	return SampleColumnUncached(X, Y, Area ? &Area->Craters : nullptr).IceCover;
}

void FAstrosolMoonGeneratorInstance::SampleHeightGridUncached(v_flt MinX, v_flt MinY, v_flt Step, int32 CountX, int32 CountY, float* OutHeights) const
{
	TSet<FIntVector> Gathered;
	GatherAcceptedCraters(MinX, MinY, MinX + Step * (CountX - 1), MinY + Step * (CountY - 1), Gathered);
	for (int32 Y = 0; Y < CountY; ++Y)
	{
		for (int32 X = 0; X < CountX; ++X)
		{
			OutHeights[Y * CountX + X] = SampleColumnUncached(MinX + Step * X, MinY + Step * Y, &Gathered).Height;
		}
	}
}

void FAstrosolMoonGeneratorInstance::SampleHeightGridCoarse(
	v_flt MinX,
	v_flt MinY,
	v_flt Step,
	int32 CountX,
	int32 CountY,
	float MinFeatureVoxels,
	float* OutHeights) const
{
	const float MinFeature = FMath::Max(MinFeatureVoxels, 0.0f);
	TSet<FIntVector> Gathered;
	const v_flt MaxX = MinX + Step * (CountX - 1);
	const v_flt MaxY = MinY + Step * (CountY - 1);
	const int32 FloorMinX = FMath::FloorToInt(FMath::Min(MinX, MaxX));
	const int32 FloorMaxX = FMath::FloorToInt(FMath::Max(MinX, MaxX));
	const int32 FloorMinY = FMath::FloorToInt(FMath::Min(MinY, MaxY));
	const int32 FloorMaxY = FMath::FloorToInt(FMath::Max(MinY, MaxY));
	for (int32 TierIndex = 0; TierIndex < 7; ++TierIndex)
	{
		const FCraterTier& Tier = Tiers[TierIndex];
		if (Tier.Cell <= 0 || static_cast<float>(Tier.RadiusMax) < MinFeature)
		{
			continue;
		}

		const int32 CellMinX = FloorDiv(FloorMinX, Tier.Cell) - 1;
		const int32 CellMaxX = FloorDiv(FloorMaxX, Tier.Cell) + 1;
		const int32 CellMinY = FloorDiv(FloorMinY, Tier.Cell) - 1;
		const int32 CellMaxY = FloorDiv(FloorMaxY, Tier.Cell) + 1;
		for (int32 CellY = CellMinY; CellY <= CellMaxY; ++CellY)
		{
			for (int32 CellX = CellMinX; CellX <= CellMaxX; ++CellX)
			{
				if (!CraterAccepted(TierIndex, CellX, CellY))
				{
					continue;
				}
				Gathered.Add(FIntVector(CellX, CellY, TierIndex));
			}
		}
	}

	for (int32 Y = 0; Y < CountY; ++Y)
	{
		for (int32 X = 0; X < CountX; ++X)
		{
			const v_flt SampleX = MinX + Step * X;
			const v_flt SampleY = MinY + Step * Y;
			FCraterHit Small;
			for (int32 Index = 0; Index < 4; ++Index)
			{
				if (static_cast<float>(Tiers[Index].RadiusMax) < MinFeature)
				{
					continue;
				}
				Small = CombineHits(Small, SampleTier(SampleX, SampleY, Tiers[Index], &Gathered));
			}

			FCraterHit Large;
			for (int32 Index = 4; Index < 7; ++Index)
			{
				if (static_cast<float>(Tiers[Index].RadiusMax) < MinFeature)
				{
					continue;
				}
				Large = CombineHits(Large, SampleTier(SampleX, SampleY, Tiers[Index], &Gathered));
			}

			const float Drop = Large.Drop + Small.Drop;
			const float Raw = BaseHeight + SampleHills(SampleX, SampleY) - Drop;
			const float FloorZ = static_cast<float>(BedrockThickness + 1);
			OutHeights[Y * CountX + X] = FMath::Max(FloorZ, Raw);
		}
	}
}

void FAstrosolMoonGeneratorInstance::GatherHeightArea(v_flt MinX, v_flt MinY, v_flt MaxX, v_flt MaxY, FHeightArea& Out) const
{
	GatherAcceptedCraters(MinX, MinY, MaxX, MaxY, Out.Craters);
}

float FAstrosolMoonGeneratorInstance::SampleHeightInArea(const FHeightArea& Area, v_flt X, v_flt Y) const
{
	return SampleColumnUncached(X, Y, &Area.Craters).Height;
}

void FAstrosolMoonGeneratorInstance::GetHeightLimits(float& OutMin, float& OutMax) const
{
	OutMin = FMath::Max(static_cast<float>(BedrockThickness + 1), BaseHeight - HillAmplitude - MaxCraterDepth);
	OutMax = BaseHeight + HillAmplitude + RimHeightMax;
}

float FAstrosolMoonGeneratorInstance::HashUnit(int32 Hash) const
{
	return static_cast<float>(PosMod(Hash, 1000)) / 1000.0f;
}

int32 FAstrosolMoonGeneratorInstance::HostIndexForDepth(float Depth) const
{
	if (Depth < LayerEnds[0])
	{
		return MatRegolith;
	}
	if (Depth < LayerEnds[1])
	{
		return MatBreccia;
	}
	if (Depth < LayerEnds[2])
	{
		return MatBasalt;
	}
	if (Depth < LayerEnds[3])
	{
		return MatDarkBasalt;
	}
	if (Depth < LayerEnds[4])
	{
		return MatGabbro;
	}
	if (Depth < LayerEnds[5])
	{
		return MatNorite;
	}
	if (Depth < LayerEnds[6])
	{
		return MatPyroxenite;
	}
	if (Depth < LayerEnds[7])
	{
		return MatPeridotite;
	}
	return MatHotPeridotite;
}

void FAstrosolMoonGeneratorInstance::AddHostJoinMaterials(FVoxelMaterialBuilder& Builder, float Depth, float Scale) const
{
	if (Scale <= 0.0f)
	{
		return;
	}

	constexpr float JoinBlendM = 1.0f;
	const float Half = 0.5f * JoinBlendM;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const float Join = LayerEnds[Index];
		if (Index > 0 && Join + 0.001f < LayerEnds[Index - 1])
		{
			static bool bLoggedLayerOrder = false;
			if (!bLoggedLayerOrder)
			{
				bLoggedLayerOrder = true;
				AstrosolLogFailure(
					TEXT("AstrosolMoonGenerator layer join"),
					TEXT("FAstrosolMoonGeneratorInstance::AddHostJoinMaterials"),
					FString::Printf(
						TEXT("Host layer ends are out of order at index %d (%.2f after %.2f). That join stayed a hard switch."),
						Index,
						Join,
						LayerEnds[Index - 1]));
			}
			continue;
		}
		if (Depth < Join - Half || Depth > Join + Half)
		{
			continue;
		}

		const float T = FMath::Clamp((Depth - (Join - Half)) / JoinBlendM, 0.0f, 1.0f);
		const int32 Upper = HostIndexForDepth(FMath::Max(Join - Half - 0.01f, 0.0f));
		const int32 Lower = HostIndexForDepth(Join + Half + 0.01f);
		if (Upper == Lower)
		{
			Builder.AddMultiIndex(Upper, Scale);
			return;
		}
		Builder.AddMultiIndex(Upper, Scale * (1.0f - T));
		Builder.AddMultiIndex(Lower, Scale * T);
		return;
	}

	Builder.AddMultiIndex(HostIndexForDepth(FMath::Max(Depth, 0.0f)), Scale);
}

float FAstrosolMoonGeneratorInstance::CurvePercent(const FOreDef& Ore, float Depth) const
{
	const int32 Count = Ore.Points.Num();
	if (Count == 0)
	{
		return 0.0f;
	}
	if (Depth < Ore.Points[0].Depth || Depth > Ore.Points[Count - 1].Depth)
	{
		return 0.0f;
	}
	if (Count == 1)
	{
		return FMath::Clamp(Ore.Points[0].Percent, 0.0f, 100.0f);
	}
	for (int32 Index = 0; Index < Count - 1; ++Index)
	{
		const FCurvePoint& A = Ore.Points[Index];
		const FCurvePoint& B = Ore.Points[Index + 1];
		if (Depth > B.Depth)
		{
			continue;
		}
		const float Span = B.Depth - A.Depth;
		if (Span <= 0.0f)
		{
			return FMath::Clamp(B.Percent, 0.0f, 100.0f);
		}
		const float T = (Depth - A.Depth) / Span;
		return FMath::Clamp(FMath::Lerp(A.Percent, B.Percent, T), 0.0f, 100.0f);
	}
	return 0.0f;
}

bool FAstrosolMoonGeneratorInstance::OreSiteHit(int32 X, int32 Y, int32 Z, const FOreDef& Ore, float Curve) const
{
	if (Ore.SiteSpan <= 0 || Curve <= 0.0f)
	{
		return false;
	}
	const int32 Cx = FloorDiv(X, OreSiteSize);
	const int32 Cy = FloorDiv(Y, OreSiteSize);
	const int32 Cz = FloorDiv(Z, OreSiteSize);
	const int32 Host = Hash3(Cx + Ore.Salt, Cy - Ore.Salt, Cz + Ore.Salt * 3);
	if (PosMod(Host, Ore.SiteSpan) != 0)
	{
		return false;
	}
	const float Unit = static_cast<float>(Hash3(Cx + Ore.Salt + 17, Cy - Ore.Salt - 9, Cz + Ore.Salt) & 0xffff) / 65535.f;
	return Unit < (Curve / 100.0f);
}

int32 FAstrosolMoonGeneratorInstance::OreIndexAt(int32 X, int32 Y, int32 Z, float Depth) const
{
	int32 Passed[16];
	int32 Count = 0;
	for (const FOreDef& Ore : Ores)
	{
		if (Depth < Ore.MinDepth || Depth > Ore.MaxDepth)
		{
			continue;
		}
		const float Curve = CurvePercent(Ore, Depth);
		if (Curve <= 0.0f)
		{
			continue;
		}
		if (!OreSiteHit(X, Y, Z, Ore, Curve))
		{
			continue;
		}
		if (Noise3(X + Ore.Salt, Y - Ore.Salt, Z + Ore.Salt, OrePocketPeriod) < OrePocketThreshold)
		{
			continue;
		}
		if (Count < 16)
		{
			Passed[Count++] = Ore.MaterialIndex;
		}
	}
	if (Count == 0)
	{
		return INDEX_NONE;
	}
	if (Count == 1)
	{
		return Passed[0];
	}
	return Passed[PosMod(Hash3(X + 503, Y + 911, Z + 127), Count)];
}

int32 FAstrosolMoonGeneratorInstance::MaterialIndexAt(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FColumnSample& Sample) const
{
	const float Depth = Sample.Height - Z;
	if (Depth >= static_cast<float>(ColumnDepth))
	{
		return MatBedrock;
	}

	// PROTECTED FIX: ice visible at a distance. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Without this handling ice disappeared on coarser, distant terrain.
	// Ice stays a one-block sheet on the finished column. Coarse LOD samples sit
	// on a 2^LOD grid, so the solid corner that paints the surface can land
	// outside that sheet even when SampleColumn stored ice for this column.
	int32 SafeLod = LOD;
	if (SafeLod < 0)
	{
		static bool bLoggedLod = false;
		if (!bLoggedLod)
		{
			bLoggedLod = true;
			AstrosolLogFailure(
				TEXT("AstrosolMoonGenerator LOD ice"),
				TEXT("FAstrosolMoonGeneratorInstance::MaterialIndexAt"),
				FString::Printf(TEXT("LOD %d is negative. Ice sampling used LOD 0."), LOD));
		}
		SafeLod = 0;
	}
	else if (SafeLod > 20)
	{
		static bool bLoggedLodHigh = false;
		if (!bLoggedLodHigh)
		{
			bLoggedLodHigh = true;
			AstrosolLogFailure(
				TEXT("AstrosolMoonGenerator LOD ice"),
				TEXT("FAstrosolMoonGeneratorInstance::MaterialIndexAt"),
				FString::Printf(TEXT("LOD %d is above 20. Ice sampling clamped the LOD step."), LOD));
		}
		SafeLod = 20;
	}
	float IceBelow = 1.25f;
	float IceAbove = 0.75f;
	if (SafeLod > 0)
	{
		const float LodStep = static_cast<float>(1 << SafeLod);
		IceBelow = FMath::Max(IceBelow, LodStep);
		IceAbove = FMath::Max(IceAbove, LodStep);
	}
	const bool bIceSheet = Sample.IceCover > 0.0f && Z >= Sample.Height - IceBelow && Z <= Sample.Height + IceAbove;
	if (bIceSheet)
	{
		return MatIce;
	}
	const int32 Host = HostIndexForDepth(FMath::Max(Depth, 0.0f));
	if (Host == MatRegolith || Depth >= LayerEnds[7])
	{
		return Host;
	}
	const int32 Ore = OreIndexAt(FMath::FloorToInt(X), FMath::FloorToInt(Y), FMath::FloorToInt(Z), Depth);
	return Ore == INDEX_NONE ? Host : Ore;
}

float FAstrosolMoonGeneratorInstance::TerrainDensity(v_flt X, v_flt Y, v_flt Z, const FColumnSample& Sample) const
{
	const float BedrockBottom = Sample.Height - static_cast<float>(ColumnDepth + BedrockThickness);
	if (Z < BedrockBottom)
	{
		return 1.0f;
	}
	return (Z - Sample.Height) / 5.f;
}

v_flt FAstrosolMoonGeneratorInstance::DensityFromColumn(v_flt X, v_flt Y, v_flt Z, const FColumnSample& Sample) const
{
	return TerrainDensity(X, Y, Z, Sample);
}

FVoxelMaterial FAstrosolMoonGeneratorInstance::MaterialFromColumn(
	v_flt X,
	v_flt Y,
	v_flt Z,
	int32 LOD,
	const FColumnSample& Sample) const
{
	FVoxelMaterialBuilder Builder;
	const int32 Index = MaterialIndexAt(X, Y, Z, LOD, Sample);
	if (MaterialConfig == EVoxelMaterialConfig::MultiIndex)
	{
		Builder.SetMaterialConfig(EVoxelMaterialConfig::MultiIndex);
		const float Depth = Sample.Height - Z;
		if (Index == MatIce)
		{
			const float IceW = FMath::Clamp(Sample.IceCover, 0.0f, 1.0f);
			Builder.AddMultiIndex(MatIce, IceW);
			if (IceW < 1.0f)
			{
				AddHostJoinMaterials(Builder, FMath::Max(Depth, 0.0f), 1.0f - IceW);
			}
		}
		else if (Index >= MatCristobalite)
		{
			const int32 Host = HostIndexForDepth(FMath::Max(Depth, 0.0f));
			Builder.AddMultiIndex(Host, 0.55f);
			Builder.AddMultiIndex(Index, 0.45f);
		}
		else if (Index == MatBedrock)
		{
			Builder.AddMultiIndex(Index, 1.0f);
		}
		else
		{
			AddHostJoinMaterials(Builder, FMath::Max(Depth, 0.0f), 1.0f);
		}
		return Builder.Build();
	}

	Builder.SetMaterialConfig(EVoxelMaterialConfig::RGB);
	const bool bIceSheet = Index == MatIce && Sample.IceCover >= 0.5f;
	Builder.SetColor(bIceSheet ? IceColor : GroundColor);
	return Builder.Build();
}

void FAstrosolMoonGeneratorInstance::GetValues(
	TVoxelQueryZone<FVoxelValue>& QueryZone,
	int32 LOD,
	const FVoxelItemStack& Items) const
{
	(void)Items;
	const v_flt MinX = static_cast<v_flt>(QueryZone.Bounds.Min.X);
	const v_flt MinY = static_cast<v_flt>(QueryZone.Bounds.Min.Y);
	const v_flt MaxX = static_cast<v_flt>(QueryZone.Bounds.Max.X - 1);
	const v_flt MaxY = static_cast<v_flt>(QueryZone.Bounds.Max.Y - 1);
	TSet<FIntVector> Gathered;
	const TSet<FIntVector>* GatheredPtr = nullptr;
	// PROTECTED FIX: gather craters once per zone. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Walking every crater for each column slowed generation. Coarse zones skip the gather on
	// purpose.
	// Full-detail zones reuse one accept set. Coarser steps sample few columns, so
	// CachedColumn(X, Y, nullptr) is cheaper than evaluating every crater cell.
	if (QueryZone.Step == 1 && QueryZone.Bounds.IsValid())
	{
		GatherAcceptedCraters(MinX, MinY, MaxX, MaxY, Gathered);
		GatheredPtr = &Gathered;
	}

	const bool bApplyShapers = WorldLayout.IsValid() && WorldLayout->HasShapers();
	FAstrosolTerrainShapers Shapers;
	if (bApplyShapers)
	{
		WorldLayout->GatherShapers(QueryZone.Bounds, LOD, Shapers);
	}

	for (VOXEL_QUERY_ZONE_ITERATE(QueryZone, X))
	{
		for (VOXEL_QUERY_ZONE_ITERATE(QueryZone, Y))
		{
			const FColumnSample Sample = CachedColumn(static_cast<v_flt>(X), static_cast<v_flt>(Y), GatheredPtr);
			for (VOXEL_QUERY_ZONE_ITERATE(QueryZone, Z))
			{
				float Density = DensityFromColumn(X, Y, Z, Sample);
				if (bApplyShapers && !Shapers.IsEmpty())
				{
					Density = Shapers.ApplyDensity(FVector(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z)), Density);
				}
				QueryZone.Set(X, Y, Z, FVoxelValue(Density));
			}
		}
	}
}

void FAstrosolMoonGeneratorInstance::GetMaterials(
	TVoxelQueryZone<FVoxelMaterial>& QueryZone,
	int32 LOD,
	const FVoxelItemStack& Items) const
{
	(void)Items;
	const v_flt MinX = static_cast<v_flt>(QueryZone.Bounds.Min.X);
	const v_flt MinY = static_cast<v_flt>(QueryZone.Bounds.Min.Y);
	const v_flt MaxX = static_cast<v_flt>(QueryZone.Bounds.Max.X - 1);
	const v_flt MaxY = static_cast<v_flt>(QueryZone.Bounds.Max.Y - 1);
	TSet<FIntVector> Gathered;
	const TSet<FIntVector>* GatheredPtr = nullptr;
	// PROTECTED FIX: gather craters once per zone. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Walking every crater for each column slowed generation. Coarse zones skip the gather on
	// purpose.
	// Full-detail zones reuse one accept set. Coarser steps sample few columns, so
	// CachedColumn(X, Y, nullptr) is cheaper than evaluating every crater cell.
	if (QueryZone.Step == 1 && QueryZone.Bounds.IsValid())
	{
		GatherAcceptedCraters(MinX, MinY, MaxX, MaxY, Gathered);
		GatheredPtr = &Gathered;
	}

	const bool bApplyShapers = WorldLayout.IsValid() && WorldLayout->HasMaterialShapers();
	FAstrosolTerrainShapers Shapers;
	if (bApplyShapers)
	{
		WorldLayout->GatherShapers(QueryZone.Bounds, LOD, Shapers);
	}

	for (VOXEL_QUERY_ZONE_ITERATE(QueryZone, X))
	{
		for (VOXEL_QUERY_ZONE_ITERATE(QueryZone, Y))
		{
			const FColumnSample Sample = CachedColumn(static_cast<v_flt>(X), static_cast<v_flt>(Y), GatheredPtr);
			for (VOXEL_QUERY_ZONE_ITERATE(QueryZone, Z))
			{
				if (bApplyShapers && !Shapers.IsEmpty())
				{
					const int32 Shaped = Shapers.ApplyMaterial(FVector(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z)));
					if (Shaped != INDEX_NONE)
					{
						FVoxelMaterialBuilder Builder;
						Builder.SetMaterialConfig(MaterialConfig);
						if (MaterialConfig == EVoxelMaterialConfig::MultiIndex)
						{
							Builder.AddMultiIndex(Shaped, 1.0f);
						}
						else if (MaterialConfig == EVoxelMaterialConfig::SingleIndex)
						{
							Builder.SetSingleIndex(Shaped);
						}
						else
						{
							Builder.SetColor(GroundColor);
						}
						QueryZone.Set(X, Y, Z, Builder.Build());
						continue;
					}
				}
				QueryZone.Set(X, Y, Z, MaterialFromColumn(X, Y, Z, LOD, Sample));
			}
		}
	}
}

v_flt FAstrosolMoonGeneratorInstance::GetValueImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const
{
	(void)Items;
	// Every LOD reads the same finished column: height, host rock, ores, and ice.
	const FColumnSample Sample = SampleColumn(X, Y);
	float Density = DensityFromColumn(X, Y, Z, Sample);
	if (WorldLayout.IsValid() && WorldLayout->HasShapers()
		&& (Density < 0.0f || WorldLayout->GetMaxRise() > 0.0f))
	{
		// Single samples come in runs, so each thread keeps the shapers of a few nearby blocks.
		struct FShaperBlock
		{
			uint64 Serial = 0;
			FIntVector Key = FIntVector::ZeroValue;
			int32 Lod = 0;
			FAstrosolTerrainShapers Shapers;
		};
		constexpr int32 BlockSize = 16;
		static thread_local FShaperBlock Blocks[16];
		const FIntVector Key(
			FMath::FloorToInt32(X / BlockSize),
			FMath::FloorToInt32(Y / BlockSize),
			FMath::FloorToInt32(Z / BlockSize));
		const uint64 Serial = WorldLayout->GetSerial();
		FShaperBlock& Block = Blocks[(Key.X & 1) | ((Key.Y & 1) << 1) | ((Key.Z & 3) << 2)];
		if (Block.Serial != Serial || Block.Key != Key || Block.Lod != LOD)
		{
			Block.Serial = Serial;
			Block.Key = Key;
			Block.Lod = LOD;
			const FIntVector Min = Key * BlockSize;
			WorldLayout->GatherShapers(FVoxelIntBox(Min, Min + FIntVector(BlockSize)), LOD, Block.Shapers);
		}
		if (!Block.Shapers.IsEmpty())
		{
			Density = Block.Shapers.ApplyDensity(FVector(X, Y, Z), Density);
		}
	}
	return Density;
}

FVoxelMaterial FAstrosolMoonGeneratorInstance::GetMaterialImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const
{
	// Every LOD reads the same finished column: height, host rock, ores, and ice.
	const FColumnSample Sample = SampleColumn(X, Y);
	if (WorldLayout.IsValid() && WorldLayout->HasMaterialShapers())
	{
		FAstrosolTerrainShapers Shapers;
		const FVoxelIntBox SampleBounds(
			FIntVector(FMath::FloorToInt(X), FMath::FloorToInt(Y), FMath::FloorToInt(Z)),
			FIntVector(FMath::FloorToInt(X) + 1, FMath::FloorToInt(Y) + 1, FMath::FloorToInt(Z) + 1));
		WorldLayout->GatherShapers(SampleBounds, LOD, Shapers);
		if (!Shapers.IsEmpty())
		{
			const int32 Shaped = Shapers.ApplyMaterial(FVector(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z)));
			if (Shaped != INDEX_NONE)
			{
				FVoxelMaterialBuilder Builder;
				Builder.SetMaterialConfig(MaterialConfig);
				if (MaterialConfig == EVoxelMaterialConfig::MultiIndex)
				{
					Builder.AddMultiIndex(Shaped, 1.0f);
				}
				else if (MaterialConfig == EVoxelMaterialConfig::SingleIndex)
				{
					Builder.SetSingleIndex(Shaped);
				}
				else
				{
					Builder.SetColor(GroundColor);
				}
				return Builder.Build();
			}
		}
	}
	return MaterialFromColumn(X, Y, Z, LOD, Sample);
}

TVoxelRange<v_flt> FAstrosolMoonGeneratorInstance::GetValueRangeImpl(const FVoxelIntBox& Bounds, int32 LOD, const FVoxelItemStack& Items) const
{
	// SampleHills weights sum to 1, so the taller 2.5 m hills stay inside +/-HillAmplitude.
	const float HillExtent = HillAmplitude;
	const float MinHeight = FMath::Max(static_cast<float>(BedrockThickness + 1), BaseHeight - HillExtent - MaxCraterDepth);
	float MaxHeight = BaseHeight + HillExtent + RimHeightMax;
	const bool bHasShapers = WorldLayout.IsValid() && WorldLayout->HasShapers();
	if (bHasShapers)
	{
		MaxHeight += WorldLayout->GetMaxRise();
	}
	if (static_cast<float>(Bounds.Min.Z) > MaxHeight)
	{
		return TVoxelRange<v_flt>(0.2f, 2.0f);
	}

	const float BedrockBottom = MinHeight - static_cast<float>(ColumnDepth + BedrockThickness);
	if (static_cast<float>(Bounds.Max.Z) < BedrockBottom)
	{
		return TVoxelRange<v_flt>(0.2f, 2.0f);
	}

	const bool bMayShape = bHasShapers && WorldLayout->MayShapeBounds(Bounds, LOD);
	const bool bFullyUnderground = static_cast<float>(Bounds.Max.Z) < MinHeight - 1.0f;
	if (bFullyUnderground && !bMayShape)
	{
		return TVoxelRange<v_flt>(-2.0f, -0.2f);
	}

	const TVoxelRange<v_flt> Height(MinHeight, MaxHeight);
	TVoxelRange<v_flt> Value = TVoxelRange<v_flt>(Bounds.Min.Z, Bounds.Max.Z) - Height;
	Value /= 5.f;
	if (bMayShape)
	{
		return TVoxelRange<v_flt>(FMath::Min(Value.Min, -0.2f), FMath::Max(Value.Max, 0.2f));
	}
	return Value;
}

FVector FAstrosolMoonGeneratorInstance::GetUpVector(v_flt X, v_flt Y, v_flt Z) const
{
	return FVector::UpVector;
}
