#pragma once

#include "CoreMinimal.h"
#include "Math/Float16Color.h"

struct FAstrosolTerrainHeights;
struct FAstrosolDustMapState;

/**
 * One finished dust map. Texel (X, Y) is centered at OriginCm + (X + 0.5, Y + 0.5) * TexelCm, row by row.
 * Texels, in meters and 0..1 weights:
 *   R ground height in meters above RefCm.Z (always valid, also where coverage is 0)
 *   G sun exposure 0..1, eased and blurred, already multiplied by coverage
 *   B gas giant exposure 0..1, same treatment
 *   A coverage 0..1 of rendered terrain
 * Exposure says only whether that light reaches the ground. It carries no radiation or brightness.
 */
struct FAstrosolDustField
{
	int32 Size = 0;
	double TexelCm = 200.0;
	FVector2D OriginCm = FVector2D::ZeroVector;
	TArray<FFloat16Color> Texels;
	/** Lowest and highest ground in the map, meters above RefCm.Z. */
	float MinHeightM = 0.0f;
	float MaxHeightM = 0.0f;
};

struct FAstrosolDustMapInput
{
	FVector CameraCm = FVector::ZeroVector;
	/** Directions toward each light, already clamped above the horizon. */
	FVector TowardSun = FVector::UpVector;
	FVector TowardGiant = FVector::UpVector;
	/** True while that light has, or is fading from, any dust strength. */
	bool bSunActive = false;
	bool bGiantActive = false;
	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> Heights;
	float FadeSeconds = 10.0f;
};

/** Works out on background workers which ground each sky light reaches. All calls are on the game thread. */
class FAstrosolDustMap
{
public:
	FAstrosolDustMap();
	~FAstrosolDustMap();

	/** Reads config. RefCm is the fixed origin for every height this map produces. */
	void Init(UWorld* World, const FVector& RefCm);

	/** Cancels and waits for background work. */
	void Shutdown();

	/** Cheap per-frame call. Starts background work when needed. */
	void Update(const FAstrosolDustMapInput& Input, float DeltaSeconds);

	/** Hands over at most one finished map. bOutFar tells which level. False when none is waiting. */
	bool TakeFinished(TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe>& OutField, bool& bOutFar);

	/** Records a dug or placed voxel near WorldCm. */
	void NotifyTerrainEdited(const FVector& WorldCm);

	/**
	 * Reads the latest installed map at WorldCm, preferring the near map.
	 * OutGroundCm is absolute world Z. False when no map covers that spot.
	 */
	bool Sample(const FVector& WorldCm, float& OutSun, float& OutGiant, double& OutGroundCm) const;

private:
	TUniquePtr<FAstrosolDustMapState> State;
};
