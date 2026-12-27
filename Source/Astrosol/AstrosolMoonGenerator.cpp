#include "AstrosolMoonGenerator.h"
#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "VoxelMaterialBuilder.h"

TVoxelSharedRef<FVoxelGeneratorInstance> UAstrosolMoonGenerator::GetInstance()
{
	return MakeVoxelShared<FAstrosolMoonGeneratorInstance>(*this);
}

FAstrosolMoonGeneratorInstance::FAstrosolMoonGeneratorInstance(UAstrosolMoonGenerator& Generator)
	: Super(&Generator)
	, NoiseHeight(Generator.NoiseHeight)
	, GroundOffset(Generator.GroundOffset)
	, NoiseFrequency(Generator.NoiseFrequency)
	, Seed(AstrosolGameConfig::GetWorldSeed())
	, GroundColor(Generator.GroundColor)
{
}

void FAstrosolMoonGeneratorInstance::Init(const FVoxelGeneratorInit& InitStruct)
{
	if (NoiseHeight <= 0.f || NoiseFrequency <= 0.f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator init"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(TEXT("NoiseHeight=%f NoiseFrequency=%f Seed=%d"), NoiseHeight, NoiseFrequency, Seed));
	}

	const float OriginHeight = SampleHeight(0.f, 0.f);
	if (OriginHeight < 1.f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonGenerator surface height"),
			TEXT("FAstrosolMoonGeneratorInstance::Init"),
			FString::Printf(
				TEXT("Origin surface is %.2f voxels; GroundOffset=%.2f NoiseHeight=%.2f. Surface should stay above Z=0."),
				OriginHeight,
				GroundOffset,
				NoiseHeight));
	}
}

float FAstrosolMoonGeneratorInstance::HashToUnit(int32 X, int32 Y) const
{
	uint32 Hash = static_cast<uint32>(X) * 374761393u + static_cast<uint32>(Y) * 668265263u + static_cast<uint32>(Seed) * 362437u;
	Hash = (Hash ^ (Hash >> 13)) * 1274126177u;
	Hash ^= Hash >> 16;
	return (Hash & 0x00FFFFFFu) / 16777215.f;
}

float FAstrosolMoonGeneratorInstance::SmoothNoise(v_flt X, v_flt Y) const
{
	const int32 X0 = FMath::FloorToInt(X);
	const int32 Y0 = FMath::FloorToInt(Y);
	const float Tx = FMath::SmoothStep(0.f, 1.f, static_cast<float>(X - X0));
	const float Ty = FMath::SmoothStep(0.f, 1.f, static_cast<float>(Y - Y0));

	const float V00 = HashToUnit(X0, Y0);
	const float V10 = HashToUnit(X0 + 1, Y0);
	const float V01 = HashToUnit(X0, Y0 + 1);
	const float V11 = HashToUnit(X0 + 1, Y0 + 1);

	const float A = FMath::Lerp(V00, V10, Tx);
	const float B = FMath::Lerp(V01, V11, Tx);
	return FMath::Lerp(A, B, Ty) * 2.f - 1.f;
}

float FAstrosolMoonGeneratorInstance::SampleHeight(v_flt X, v_flt Y) const
{
	const float N0 = SmoothNoise(X * NoiseFrequency, Y * NoiseFrequency);
	const float N1 = SmoothNoise(X * NoiseFrequency * 2.3f + 19.f, Y * NoiseFrequency * 2.3f - 7.f);
	return GroundOffset + (N0 * 0.75f + N1 * 0.25f) * NoiseHeight;
}

v_flt FAstrosolMoonGeneratorInstance::GetValueImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const
{
	const float Height = SampleHeight(X, Y);
	// Positive value is empty, negative value is solid.
	return (Z - Height) / 5.f;
}

FVoxelMaterial FAstrosolMoonGeneratorInstance::GetMaterialImpl(v_flt X, v_flt Y, v_flt Z, int32 LOD, const FVoxelItemStack& Items) const
{
	FVoxelMaterialBuilder Builder;
	Builder.SetMaterialConfig(EVoxelMaterialConfig::RGB);
	Builder.SetColor(GroundColor);
	return Builder.Build();
}

TVoxelRange<v_flt> FAstrosolMoonGeneratorInstance::GetValueRangeImpl(const FVoxelIntBox& Bounds, int32 LOD, const FVoxelItemStack& Items) const
{
	const TVoxelRange<v_flt> Height(GroundOffset - NoiseHeight, GroundOffset + NoiseHeight);
	TVoxelRange<v_flt> Value = TVoxelRange<v_flt>(Bounds.Min.Z, Bounds.Max.Z) - Height;
	Value /= 5.f;
	return Value;
}

FVector FAstrosolMoonGeneratorInstance::GetUpVector(v_flt X, v_flt Y, v_flt Z) const
{
	return FVector::UpVector;
}
