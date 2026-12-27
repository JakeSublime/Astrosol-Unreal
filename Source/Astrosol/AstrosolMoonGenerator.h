#pragma once

#include "CoreMinimal.h"
#include "VoxelGenerators/VoxelGeneratorHelpers.h"
#include "AstrosolMoonGenerator.generated.h"

class UAstrosolMoonGenerator;

/**
 * Simple C++ heightfield generator for MoonWorld.
 * Density is smooth (not cubic). Voxel Graphs are not used.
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

private:
	float SampleHeight(v_flt X, v_flt Y) const;
	float HashToUnit(int32 X, int32 Y) const;
	float SmoothNoise(v_flt X, v_flt Y) const;

	const float NoiseHeight;
	const float GroundOffset;
	const float NoiseFrequency;
	const int32 Seed;
	const FColor GroundColor;
};
