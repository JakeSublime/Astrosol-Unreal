#pragma once

#include "CoreMinimal.h"

/**
 * Read-only view of where generated caves break through the surface.
 * Positions and heights are in voxels (1 voxel = 1 m). Every method is thread-safe.
 * Get it from FAstrosolWorldLayout::GetCaveOpenings().
 */
class IAstrosolCaveOpenings
{
public:
	virtual ~IAstrosolCaveOpenings() = default;

	/** True when a cave opening, widened by Margin, touches the disc at (X, Y). May build layout cells: worker threads only. */
	virtual bool IsNearOpening(double X, double Y, float Margin) const = 0;

	/**
	 * Lowers a grid of base terrain heights to the floor of any opening that is open to the sky.
	 * InOutHeights holds CountX * CountY base heights, row by row, starting at (MinX, MinY) every Step voxels.
	 * Openings narrower than MinWidth are skipped. May build layout cells: worker threads only.
	 */
	virtual void LowerHeights(double MinX, double MinY, double Step, int32 CountX, int32 CountY, float MinWidth, float* InOutHeights) const = 0;

	/**
	 * Lowest floor height of any opening that touches the rectangle. False when there is none
	 * or when the cells there are not built yet. Never builds: safe on the game thread.
	 * OutReady is false when some cell there was not built yet.
	 */
	virtual bool FindOpeningFloor(double MinX, double MinY, double MaxX, double MaxY, float& OutFloorZ, bool& OutReady) const = 0;

	/** Builds the opening data for the rectangle. Worker threads only. */
	virtual void PrepareOpenings(double MinX, double MinY, double MaxX, double MaxY) const = 0;
};
