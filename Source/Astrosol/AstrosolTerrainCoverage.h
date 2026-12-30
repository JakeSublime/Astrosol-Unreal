#pragma once

#include "CoreMinimal.h"

class AVoxelWorld;
struct FAstrosolTerrainCoverageState;

/** Which terrain chunks are on screen and at what LOD. Game thread only. Read-only toward the terrain. */
class FAstrosolTerrainCoverage
{
public:
	FAstrosolTerrainCoverage();
	~FAstrosolTerrainCoverage();

	/** Re-reads the visible chunks. Returns true when coverage changed since the last call. */
	bool Refresh(AVoxelWorld* VoxelWorld);

	/**
	 * LOD of the visible terrain chunk over voxel XY whose height span contains or is nearest Z.
	 * INDEX_NONE when no terrain is shown there.
	 */
	int32 GetLOD(double X, double Y, double Z) const;

	/** False when coverage cannot be read, so callers should show features everywhere. */
	bool IsAvailable() const;

	/**
	 * Covered XY rectangles in voxel coordinates. Min is inclusive and Max is exclusive.
	 * Empty when coverage is unavailable or nothing is drawn. Game thread only.
	 */
	void GetCoveredRects(TArray<FIntRect>& OutRects) const;

private:
	TUniquePtr<FAstrosolTerrainCoverageState> State;
};
