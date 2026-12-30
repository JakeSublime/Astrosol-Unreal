#pragma once

#include "CoreMinimal.h"
#include "AstrosolRockShapes.h"
#include "AstrosolWorldLayout.h"

/** Settings read once from Config/rocks.cfg. Safe to copy to a worker. */
struct FAstrosolRockSettings
{
	int32 Seed = 0;
	float SmallSpacingM = 11.0f;
	float Rate[4] = { 1.0f, 0.1f, 0.33f, 0.1f };      // indexed by EGroup
	float RangeM[4] = { 125.0f, 175.0f, 350.0f, 750.0f };
	float CollisionRangeM = 60.0f;
	float ShadowRangeM = 200.0f;
	float SizeVariation = 0.33f;
	float BuryMin = 0.1f;
	float BuryMax = 0.8f;
	float UncoverNeeded = 0.8f;
	float SpawnClearM = 12.0f;
	FVector2D SpawnClearCenter = FVector2D::ZeroVector; // voxel XY
	float LandingClearM = 0.0f;                         // no rocks of any size around the drop pod
	FVector2D LandingClearCenter = FVector2D::ZeroVector;
	float MineSeconds = 1.0f;
	float MineReferenceSize = 0.293f;
	float MineExponent = 0.8f;
	float DropBase = 1.5f;
	float DropScale = 1.5f;
	int32 DropMin = 2;
	int32 DropMax = 40;

	/** Reads config and the world seed. Game thread only. */
	static FAstrosolRockSettings Load();
};

namespace AstrosolRockScatter
{
	/**
	 * Side of one scatter cell in voxels.
	 * In a rock feature, Variant is the index into AstrosolRockShapes::Shapes and
	 * VoxelLocation is the mesh origin (1 voxel = 100 cm of mesh).
	 */
	constexpr int32 CellSize = 32;

	/** Name of the world layout layer that holds one rock group. */
	FName LayerName(AstrosolRockShapes::EGroup Group);

	/** Adds one world layout layer per rock group. */
	void RegisterLayers(const FAstrosolRockSettings& Settings, TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out);

	float VolumeM3(int32 Shape, float Scale);
	float MineSeconds(const FAstrosolRockSettings& Settings, int32 Shape, float Scale);
	int32 DropCount(const FAstrosolRockSettings& Settings, int32 Shape, float Scale);
}
