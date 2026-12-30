#pragma once

#include "CoreMinimal.h"
#include "VoxelGenerators/VoxelGeneratorHelpers.h"
#include "VoxelEnums.h"
#include "VoxelQueryZone.h"
#include "VoxelValue.h"
#include "HAL/CriticalSection.h"
#include "AstrosolMoonGenerator.generated.h"

class UAstrosolMoonGenerator;
class FAstrosolWorldLayout;

/**
 * C++ density generator for MoonWorld.
 * Density is smooth (not cubic). Voxel Graphs are not used.
 * Hills, craters, ice, layers, caves, and ores read Config/*.cfg.
 */
UCLASS(Blueprintable)
class ASTROSOL_API UAstrosolMoonGenerator : public UVoxelGenerator
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator")
	float NoiseHeight = 12.f;

	// Lift the surface above Z=0 so the camera stays above the sky atmosphere planet top.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator")
	float GroundOffset = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator")
	float NoiseFrequency = 0.012f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator")
	int32 Seed = 1337;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator")
	FColor GroundColor = FColor(168, 164, 156);

	virtual TVoxelSharedRef<FVoxelGeneratorInstance> GetInstance() override;
};

class FAstrosolMoonGeneratorInstance : public TVoxelGeneratorInstanceHelper<FAstrosolMoonGeneratorInstance, UAstrosolMoonGenerator>
{
public:
	using Super = TVoxelGeneratorInstanceHelper<FAstrosolMoonGeneratorInstance, UAstrosolMoonGenerator>;

	explicit FAstrosolMoonGeneratorInstance(UAstrosolMoonGenerator& Generator);

	virtual void Init(const FVoxelGeneratorInit& InitStruct) override;
	/** Fills the world layout for this chunk before the chunk is built. */
	virtual void InitArea(const FVoxelIntBox& Bounds, int32 LOD) override;

	virtual void GetValues(TVoxelQueryZone<FVoxelValue>& QueryZone, int32 LOD, const FVoxelItemStack& Items) const override;
	virtual void GetMaterials(TVoxelQueryZone<FVoxelMaterial>& QueryZone, int32 LOD, const FVoxelItemStack& Items) const override;

	v_flt GetValueImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const;
	FVoxelMaterial GetMaterialImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const;
	TVoxelRange<v_flt> GetValueRangeImpl(const FVoxelIntBox& Bounds, int32 LOD, const FVoxelItemStack& Items) const;
	virtual FVector GetUpVector(v_flt X, v_flt Y, v_flt Z) const override final;

	/** Surface height in voxels for one column, skipping the column cache. Thread-safe. */
	float SampleHeightUncached(v_flt X, v_flt Y) const;
	int32 GetColumnDepth() const { return ColumnDepth; }
	int32 GetBedrockThickness() const { return BedrockThickness; }
	/**
	 * Surface heights in voxels for a grid of columns, row by row. OutHeights has CountX * CountY entries.
	 * Gathers craters once per grid and skips the column cache, so a wide map stays cheap. Thread-safe.
	 */
	void SampleHeightGridUncached(v_flt MinX, v_flt MinY, v_flt Step, int32 CountX, int32 CountY, float* OutHeights) const;
	/**
	 * Same grid as SampleHeightGridUncached, but skips crater tiers whose largest radius is
	 * smaller than MinFeatureVoxels. Used for wide, coarse maps. Thread-safe.
	 */
	void SampleHeightGridCoarse(v_flt MinX, v_flt MinY, v_flt Step, int32 CountX, int32 CountY, float MinFeatureVoxels, float* OutHeights) const;

	/** Craters that touch one area, gathered once so many height samples there stay cheap. */
	struct FHeightArea
	{
		TSet<FIntVector> Craters;
	};
	void GatherHeightArea(v_flt MinX, v_flt MinY, v_flt MaxX, v_flt MaxY, FHeightArea& Out) const;
	float SampleHeightInArea(const FHeightArea& Area, v_flt X, v_flt Y) const;
	/** Ice cover on the finished column, skipping the column cache. Read-only. Thread-safe. */
	float SampleIceCoverUncached(v_flt X, v_flt Y, const FHeightArea* Area = nullptr) const;
	/** Lowest and highest base terrain height anywhere. */
	void GetHeightLimits(float& OutMin, float& OutMax) const;
	int32 GetSeed() const { return Seed; }

	/** Shared world layout. Null until Init has run for a game world. */
	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> GetWorldLayout() const { return WorldLayout; }

	static const FColor IceColor;

	enum
	{
		MatRegolith = 0,
		MatIce = 1,
		MatBedrock = 2,
		MatBreccia = 3,
		MatBasalt = 4,
		MatDarkBasalt = 5,
		MatGabbro = 6,
		MatNorite = 7,
		MatPyroxenite = 8,
		MatPeridotite = 9,
		MatHotPeridotite = 10,
		MatCristobalite = 11,
		MatNativeIron = 12,
		MatNativeCopper = 13,
		MatAnorthite = 14,
		MatTroilite = 15,
		MatIlmenite = 16,
		MatTaenite = 17,
		MatChromite = 18,
		MatThorite = 19,
		MatMerrillite = 20,
		MatOlivine = 21,
		MatDiamond = 22,
		MatZircon = 23,
		MatWolframite = 24
	};

private:
	struct FCraterTier
	{
		int32 Index = 0;
		int32 Cell = 8;
		int32 RadiusMin = 2;
		int32 RadiusMax = 4;
		float Rarity = 0.75f;
		int32 Salt = 41;
		bool bBasin = false;
		int32 BasinRim = 0;
	};

	struct FCraterDef
	{
		bool bGeometry = false;
		int32 TierIndex = 0;
		int32 CellX = 0;
		int32 CellY = 0;
		int32 Hash = 0;
		float Cx = 0.0f;
		float Cy = 0.0f;
		float Radius = 0.0f;
	};

	struct FCraterHit
	{
		float Drop = 0.0f;
		bool bIce = false;
		float IceCover = 0.0f;
		bool bCovered = false;
	};

	struct FColumnSample
	{
		float Height = 20.0f;
		bool bIce = false;
		float IceCover = 0.0f;
	};

	struct FColumnCacheKey
	{
		uint64 XBits = 0;
		uint64 YBits = 0;

		bool operator==(const FColumnCacheKey& Other) const
		{
			return XBits == Other.XBits && YBits == Other.YBits;
		}

		friend uint32 GetTypeHash(const FColumnCacheKey& Key)
		{
			return HashCombine(GetTypeHash(Key.XBits), GetTypeHash(Key.YBits));
		}
	};

	struct FCurvePoint
	{
		float Depth = 0.0f;
		float Percent = 0.0f;
	};

	struct FOreDef
	{
		FString Section;
		int32 MaterialIndex = 0;
		float MinDepth = 0.0f;
		float MaxDepth = 0.0f;
		int32 SiteSpan = 7;
		int32 Salt = 0;
		TArray<FCurvePoint> Points;
	};

	FColumnSample SampleColumn(v_flt X, v_flt Y) const;
	FColumnSample SampleColumnUncached(v_flt X, v_flt Y, const TSet<FIntVector>* Gathered) const;
	// PROTECTED FIX: cached terrain columns. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// See AstrosolMoonGenerator.cpp.
	FColumnSample CachedColumn(v_flt X, v_flt Y, const TSet<FIntVector>* Gathered) const;
	static FColumnCacheKey MakeColumnCacheKey(v_flt X, v_flt Y);
	void GatherAcceptedCraters(v_flt MinX, v_flt MinY, v_flt MaxX, v_flt MaxY, TSet<FIntVector>& OutCraters) const;
	FCraterHit SampleAcceptedCrater(v_flt X, v_flt Y, const FCraterDef& Crater, const FCraterTier& Tier) const;
	v_flt DensityFromColumn(v_flt X, v_flt Y, v_flt Z, const FColumnSample& Sample) const;
	FVoxelMaterial MaterialFromColumn(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FColumnSample& Sample) const;
	float SampleHills(v_flt X, v_flt Y) const;
	FCraterHit SampleTier(v_flt X, v_flt Y, const FCraterTier& Tier, const TSet<FIntVector>* Gathered) const;
	FCraterHit CombineHits(const FCraterHit& A, const FCraterHit& B) const;
	FCraterDef ReadCraterDef(int32 TierIndex, int32 CellX, int32 CellY) const;
	FCraterDef MakeCraterDef(int32 TierIndex, int32 CellX, int32 CellY) const;
	float CraterFloorRadius(const FCraterDef& Def) const;
	bool CraterAccepted(int32 TierIndex, int32 CellX, int32 CellY) const;
	bool CraterBeats(const FCraterDef& Winner, const FCraterDef& Loser) const;
	bool CratersOverlap(const FCraterDef& A, const FCraterDef& B) const;
	bool NestedMicroOrSmallAllowed(const FCraterDef& Small, const FCraterDef& Large) const;
	float MicroSmallRarityScale(const FCraterDef& Def) const;
	float CraterDepth(float Radius) const;
	float RimHeight(float Radius) const;
	float RimWidth(float Radius, float RimH) const;
	float ClimbWallRun(float Radius, float Depth, float RimH, float CurrentRun) const;
	float OuterRimDrop(float Dist, float Radius, float RimW, float RimH) const;
	float Smooth01(float T) const;
	float HermiteDrop(float T, float P0, float M0, float P1, float M1) const;
	float CraterJoinWidth(float WallRun, float FloorR, float RimW) const;
	float CraterAngleWave(int32 Hash, float Dx, float Dy, int32 Harmonic, int32 Salt) const;
	float CraterLocalRadius(float Radius, int32 Hash, float Dx, float Dy) const;
	float CraterLocalRimHeight(float RimH, int32 Hash, float Dx, float Dy) const;
	float CraterWallRelief(float Dist, float FloorR, float WallRun, float BlendW, int32 Hash, float Depth, float RimH) const;
	float SampleCraterDrop(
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
		bool bShape) const;
	bool IceBowlRadii(float Radius, float& FloorR, float& WallRun) const;
	// PROTECTED FIX: crater floor ice. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// See AstrosolMoonGenerator.cpp.
	float IceCoverOnBowl(float Radius, float Dx, float Dy, bool bOnFloor, bool bOnWall, int32 Hash) const;
	int32 Hash2(int32 X, int32 Y) const;
	int32 Hash3(int32 X, int32 Y, int32 Z) const;
	int32 MixSeed(int32 N) const;
	static int32 Mix(int32 N);
	static int32 FloorDiv(int32 A, int32 B);
	static int32 PosMod(int32 A, int32 B);
	float HashToUnit(int32 X, int32 Y) const;
	float Hash3ToUnit(int32 X, int32 Y, int32 Z) const;
	float HashUnit(int32 Hash) const;
	float ValueNoise(v_flt X, v_flt Y, int32 Period) const;
	float ValueNoiseContinuous(v_flt X, v_flt Y, float Period) const;
	float Noise3(int32 X, int32 Y, int32 Z, int32 Period) const;
	float SeedPhase() const;
	void LoadTier(int32 Index, const TCHAR* Name, int32 Cell, int32 RadiusMin, int32 RadiusMax, float Rarity, int32 Salt, bool bBasin, int32 BasinRim);
	void LoadOres();
	int32 HostIndexForDepth(float Depth) const;
	void AddHostJoinMaterials(class FVoxelMaterialBuilder& Builder, float Depth, float Scale) const;
	int32 OreIndexAt(int32 X, int32 Y, int32 Z, float Depth) const;
	float CurvePercent(const FOreDef& Ore, float Depth) const;
	bool OreSiteHit(int32 X, int32 Y, int32 Z, const FOreDef& Ore, float CurvePercent) const;
	float TerrainDensity(v_flt X, v_flt Y, v_flt Z, const FColumnSample& Sample) const;
	int32 MaterialIndexAt(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FColumnSample& Sample) const;

	const float GroundOffset;
	const FColor GroundColor;
	const int32 Seed;
	const float BaseHeight;
	const float HillAmplitude;
	const int32 ColumnDepth;
	const int32 BedrockThickness;
	const float CraterDepthScale;
	const float CraterMinDepth;
	const int32 RimMinRadius;
	const float RimGain;
	const float RimHeightMax;
	const float RimWidthScale;
	const float RimWidthMin;
	const float RimWidthMax;
	const float IceMinRadius;
	const float IceVolumeFraction;
	const float CraterWallAngleDeg;
	const float CraterInternalRarity;
	const float CraterWallRarity;
	const float WalkableFloorTan;
	float MaxCraterDepth;
	FCraterTier Tiers[7];
	mutable FRWLock CraterAcceptLock;
	mutable TMap<FIntVector, uint8> CraterAcceptCache;
	mutable FRWLock CraterDefLock;
	mutable TMap<FIntVector, FCraterDef> CraterDefCache;
	mutable FRWLock ColumnCacheLock;
	mutable TMap<FColumnCacheKey, FColumnSample> ColumnCache;
	float LayerEnds[8];
	int32 OreSiteSize = 10;
	int32 OrePocketPeriod = 3;
	float OrePocketThreshold = 0.82f;
	TArray<FOreDef> Ores;
	EVoxelMaterialConfig MaterialConfig = EVoxelMaterialConfig::MultiIndex;
	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> WorldLayout;
};
