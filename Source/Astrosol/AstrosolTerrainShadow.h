#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolTerrainShadow.generated.h"

class AVoxelWorld;
class FAstrosolMoonGeneratorInstance;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;
struct FAstrosolTerrainShadowJob;

/** Generated ground heights around the camera. Texel (X, Y) is centered at Origin + (X + 0.5, Y + 0.5) * TexelCm. */
struct FAstrosolTerrainHeights
{
	int32 Size = 0;
	float TexelCm = 200.0f;
	FVector Origin = FVector::ZeroVector;
	float MaxHeight = 0.0f;
	TArray<float> Values; // cm above Origin.Z

	FVector Center() const
	{
		const double Half = 0.5 * Size * TexelCm;
		return Origin + FVector(Half, Half, 0.0);
	}

	/** Grid coordinates, where whole numbers sit on texel centers. */
	FVector3f ToGrid(const FVector& World) const
	{
		return FVector3f(
			static_cast<float>((World.X - Origin.X) / TexelCm - 0.5),
			static_cast<float>((World.Y - Origin.Y) / TexelCm - 0.5),
			static_cast<float>(World.Z - Origin.Z));
	}

	bool Contains(float X, float Y) const
	{
		return X >= 0.0f && Y >= 0.0f && X < static_cast<float>(Size - 1) && Y < static_cast<float>(Size - 1);
	}

	float Sample(float X, float Y) const
	{
		const int32 X0 = FMath::FloorToInt32(X);
		const int32 Y0 = FMath::FloorToInt32(Y);
		const float Tx = X - X0;
		const float Ty = Y - Y0;
		const float* Row = Values.GetData() + Y0 * Size + X0;
		return FMath::Lerp(FMath::Lerp(Row[0], Row[1], Tx), FMath::Lerp(Row[Size], Row[Size + 1], Tx), Ty);
	}
};

/** Which sky light a terrain shadow belongs to. */
enum class EAstrosolSkyLight : uint8
{
	Sun = 0,
	Giant = 1
};

/**
 * Blocks sun and gas giant light with a height map of the generated terrain.
 * Owned by AAstrosolSkyRig and driven from its tick.
 */
UCLASS()
class ASTROSOL_API UAstrosolTerrainShadowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolTerrainShadowComponent();

	/** Call once per frame in play. Starts background rebuilds when the camera has moved far enough. */
	void UpdateShadow(const FVector& CameraLocation, float DeltaSeconds);

	/** Attaches the blocking light function and passes the direction toward the light. */
	void DriveLight(EAstrosolSkyLight Which, UDirectionalLightComponent* Light, const FVector& TowardLight);

	/** Installed height map, shared read-only with other workers. Null until ready. */
	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> GetHeights() const { return Heights; }

	/** True once the first height map is installed. */
	bool IsReady() const;

	/** True when terrain in the height map blocks the ray. False while not ready. */
	bool IsRayBlocked(const FVector& Origin, const FVector& Direction) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FLightState
	{
		FVector Toward = FVector::UpVector;
		FVector BuiltToward = FVector::ZeroVector;
		bool bOn = false;
		bool bBuilt = false;
	};

	bool BindGenerator();
	void StartJob(const FVector& CameraLocation, bool bRebuildHeights);
	void FinishJob();
	bool UploadLight(int32 Index, TArray<float>&& Packed);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShadowMaterial;

	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> ShadowTextures;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ShadowInstances;

	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> Heights;
	TSharedPtr<FAstrosolTerrainShadowJob, ESPMode::ThreadSafe> Job;

	FLightState Lights[2];
	float SecondsSinceJob = 0.0f;
	bool bDisabled = false;

	int32 MapSize = 512;
	float TexelCm = 200.0f;
	float RebuildMoveCm = 12800.0f;
	float SkipCm = 800.0f;
	float DugReachCm = 1000.0f;
	float ToleranceCm = 200.0f;
	float SoftEdgeCm = 100.0f;
	float BiasCm = 75.0f;
	double MinDirectionDot = 0.99999;
	float JobPeriod = 0.25f;
	float RaySkipCm = 3600.0f;
};
