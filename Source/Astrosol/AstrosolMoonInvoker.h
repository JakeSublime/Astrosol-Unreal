#pragma once

#include "CoreMinimal.h"
#include "Tasks/Task.h"
#include "VoxelComponents/VoxelInvokerComponent.h"
#include "VoxelIntBox.h"
#include <atomic>
#include "AstrosolMoonInvoker.generated.h"

class AVoxelWorld;
class FAstrosolMoonGeneratorInstance;
class FAstrosolWorldLayout;
class FVoxelGeneratorInstance;
class IAstrosolCaveOpenings;

struct FAstrosolCavePrepareState
{
	std::atomic<bool> bCancel{ false };
};

struct FAstrosolCavePrepareJob
{
	UE::Tasks::FTask Task;
	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout;
	TSharedPtr<FAstrosolCavePrepareState, ESPMode::ThreadSafe> State;
	double MinX = 0.0;
	double MinY = 0.0;
	double MaxX = 0.0;
	double MaxY = 0.0;
	FIntPoint Key = FIntPoint::ZeroValue;
};

/**
 * Box invoker for the moon mine.
 * Spawn hold loads a short range around the player. Surface play loads sky-visible terrain.
 * Underground play loads a sphere around the player. Collision stays a short box.
 */
UCLASS(ClassGroup = Voxel, meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolMoonInvokerComponent : public UVoxelInvokerComponentBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	bool bUseForLOD = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	bool bUseForCollisions = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	int32 LODToSet = 0;

	/** Horizontal LOD half-extent, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float LodRangeCm = 15000.f;

	/** Spawn hold LOD half-extent, in cm. Used until ground exists under the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float SpawnRangeCm = 2400.f;

	/** Collision half-extent, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float CollisionRangeCm = 4000.f;

	/** Sky-visible crater depth cap below the local surface, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float SurfaceLoadDepthCm = 6400.f;

	/** Near 3 by 3 half-extent, in cm. One 32 m chunk. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float NearLoadRangeCm = 3200.f;

	/** Extra load below the near sky-facing surface chunk, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float NearLoadDepthCm = 3200.f;

	/** Underground neighborhood half-extent, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float UndergroundLoadRangeCm = 4800.f;

	/** Air above the invoker kept in the LOD box, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	float SkyLoadCm = 3200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	bool bUnderground = false;

	/** True while spawn hold is waiting for ground under the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	bool bSpawnHold = true;

	/** Look-ahead invokers always load a neighborhood, even near the surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	bool bForceNeighborhood = false;

	/** Near invoker loads deeper ground only in a small circle around the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	bool bNearDeepLoad = false;

	/** Column invoker that loads one sky-facing surface chunk. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel Invoker")
	bool bSurfaceColumn = false;

	void ApplyConfig();
	void RefreshInvoker();
	void PrepareSpawnLoadAfterWorldCreated();
	float GetSpawnTraceDownCm() const;
	bool HasCachedSpawnSurface() const { return bHaveSpawnSurface; }
	float GetCachedSpawnSurfaceZ() const { return CachedSpawnSurfaceZ; }

	virtual bool IsLocalInvoker_Implementation() const override;
	virtual FIntVector GetInvokerVoxelPosition_Implementation(AVoxelWorldInterface* VoxelWorld) const override;
	virtual FVoxelInvokerSettings GetInvokerSettings_Implementation(AVoxelWorldInterface* VoxelWorld) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool IsPrimarySurfaceInvoker() const;
	void StartSurfaceStreamTimer();
	void StopSurfaceStreamTimer();
	void TickSurfaceStream();
	void UpdateSurfaceColumns();
	void ClearSurfaceColumns();
	AVoxelWorld* FindVoxelWorld() const;
	const FAstrosolMoonGeneratorInstance* GetGeneratorInstance(AVoxelWorld* VoxelWorld) const;
	bool SampleSkySurfaceZ(const FAstrosolMoonGeneratorInstance& Generator, float X, float Y, float& OutHeight) const;
	const IAstrosolCaveOpenings* GetCaveOpenings(AVoxelWorld* VoxelWorld) const;
	void RequestCavePrepare(const IAstrosolCaveOpenings& Openings, FIntPoint Key, double MinX, double MinY, double MaxX, double MaxY);
	void StopCavePrepare();
	void PruneCavePrepare();
	UAstrosolMoonInvokerComponent* FindOrAddColumnInvoker(int32 ChunkX, int32 ChunkY);
	int32 ComputeSpawnDownVoxels(const FIntVector& Center, float VoxelSize) const;
	int32 ComputeSpawnFloorZ() const;
	// PROTECTED FIX: spawn loads the underfoot surface. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// See AstrosolMoonInvoker.cpp.
	void CacheSpawnSurfaceIfNeeded(AVoxelWorld* VoxelWorld) const;
	void LogPlaySpawnInvokerIfNeeded(AVoxelWorldInterface* VoxelWorld) const;
	void DisableSpawnLoadUntilSurfaceCached(FVoxelInvokerSettings& Settings) const;

	FVoxelIntBox SurfaceColumnBounds;
	TMap<FIntPoint, TObjectPtr<UAstrosolMoonInvokerComponent>> SurfaceColumnInvokers;
	TMap<FIntPoint, FVector2D> CachedColumnHeights;
	mutable TWeakObjectPtr<AVoxelWorld> CachedVoxelWorld;
	mutable const FAstrosolMoonGeneratorInstance* CachedGenerator = nullptr;
	TArray<FIntPoint> CavePrepareKeys;
	TArray<TSharedPtr<FAstrosolCavePrepareJob, ESPMode::ThreadSafe>> CavePrepareJobs;
	TSharedPtr<FAstrosolCavePrepareState, ESPMode::ThreadSafe> CavePrepareState;
	FTimerHandle SurfaceStreamTimer;
	bool bLoggedMissingWorld = false;
	mutable bool bLoggedMissingGenerator = false;
	bool bLoggedMissingCaveLayout = false;
	bool bLoggedSurfaceColumnStart = false;
	bool bSurfaceColumnsActive = false;
	bool bPreparedSpawnLoadAfterWorldCreated = false;
	bool bRefreshedAfterSpawnSurfaceCache = false;
	mutable bool bHaveSpawnSurface = false;
	mutable float CachedSpawnSurfaceZ = 0.0f;
	mutable bool bLoggedPlayInvokerVoxelPosition = false;
	mutable bool bLoggedSpawnSurfaceCache = false;
	mutable bool bLoggedSpawnSurfaceCacheFailure = false;
	mutable bool bLoggedSpawnLodBounds = false;
	mutable bool bLoggedSpawnCollisionBounds = false;
	mutable bool bLoggedSpawnLoadWaitingForSurface = false;
};
