#pragma once

#include "CoreMinimal.h"
#include "VoxelGenerators/VoxelGeneratorHelpers.h"
#include "AstrosolMoonGenerator.generated.h"

class UAstrosolMoonGenerator;

/**
 * C++ heightfield generator for MoonWorld.
 * Density is smooth (not cubic). Voxel Graphs are not used.
 * Hills, craters, and shaded ice read Config/world_generation.cfg.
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

	v_flt GetValueImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const;
	FVoxelMaterial GetMaterialImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const;
	TVoxelRange<v_flt> GetValueRangeImpl(const FVoxelIntBox& Bounds, int32 LOD, const FVoxelItemStack& Items) const;
	virtual FVector GetUpVector(v_flt X, v_flt Y, v_flt Z) const override final;

	static const FColor IceColor;

private:
	struct FCraterTier
	{
		int32 Cell = 8;
		int32 RadiusMin = 2;
		int32 RadiusMax = 4;
		float Rarity = 0.75f;
		int32 Salt = 41;
		bool bBasin = false;
		int32 BasinRim = 0;
	};

	struct FCraterHit
	{
		float Drop = 0.0f;
		bool bIce = false;
		bool bCovered = false;
	};

	struct FColumnSample
	{
		float Height = 20.0f;
		bool bIce = false;
	};

	FColumnSample SampleColumn(v_flt X, v_flt Y) const;
	float SampleHills(v_flt X, v_flt Y) const;
	FCraterHit SampleTier(v_flt X, v_flt Y, const FCraterTier& Tier) const;
	FCraterHit CombineHits(const FCraterHit& A, const FCraterHit& B) const;
	float CraterDepth(float Radius) const;
	float RimHeight(float Radius) const;
	float RimWidth(float Radius, float RimH) const;
	float OuterRimDrop(float Dist, float Radius, float RimW, float RimH) const;
	bool IceOnBowl(float Radius, float Dx, float Dy, bool bOnFloor, bool bOnWall) const;
	int32 Hash2(int32 X, int32 Y) const;
	int32 MixSeed(int32 N) const;
	static int32 Mix(int32 N);
	static int32 FloorDiv(int32 A, int32 B);
	static int32 PosMod(int32 A, int32 B);
	float HashToUnit(int32 X, int32 Y) const;
	float ValueNoise(v_flt X, v_flt Y, int32 Period) const;
	float SeedPhase() const;
	void LoadTier(int32 Index, const TCHAR* Name, int32 Cell, int32 RadiusMin, int32 RadiusMax, float Rarity, int32 Salt, bool bBasin, int32 BasinRim);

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
	float MaxCraterDepth;
	FCraterTier Tiers[7];
};
