#pragma once

#include "CoreMinimal.h"

class AVoxelWorld;

/** One point on an ore's depth curve. Depth is meters below the local surface. */
struct FAstrosolOreCurvePoint
{
	float Depth = 0.0f;
	float Percent = 0.0f;
};

/** Where one ore spawns. Built from the "spawn" block of a voxel file. */
struct FAstrosolOreSpawn
{
	FName Key;
	int32 MaterialIndex = INDEX_NONE;
	float MinDepth = 0.0f;
	float MaxDepth = 0.0f;
	/** Share of ore sites, 0 to 1, before the depth curve applies. */
	float SiteShare = 0.0f;
	int32 Salt = 0;
	/** Already expanded to three or more points. */
	TArray<FAstrosolOreCurvePoint> Curve;
};

/** One host rock layer from assets/content/layers.json. */
struct FAstrosolHostLayer
{
	FName Key;
	int32 MaterialIndex = INDEX_NONE;
	/** Meters below the local surface. The last layer runs on to bedrock whatever this says. */
	float EndDepth = 0.0f;
	bool bOres = true;
};

/**
 * The terrain materials of this run, built once from the content files.
 * Read-only after loading, so voxel workers may read it.
 */
struct FAstrosolTerrainTable
{
	/** Fixed slots. The protected ice and bedrock code relies on them. */
	static constexpr int32 IceIndex = 1;
	static constexpr int32 BedrockIndex = 2;
	static constexpr int32 MaxMaterials = 256;

	enum class EKind : uint8 { None, Host, Ore, Ice, Bedrock };

	/** Indexed by material index. */
	TArray<FName> Keys;
	TArray<EKind> Kinds;
	TArray<FString> MaterialPaths;
	TMap<FName, int32> IndexByKey;
	/** Top to bottom. */
	TArray<FAstrosolHostLayer> Layers;
	/** In the order the generator tries them. */
	TArray<FAstrosolOreSpawn> Ores;

	FName KeyFor(int32 Index) const { return Keys.IsValidIndex(Index) ? Keys[Index] : NAME_None; }
	int32 IndexFor(FName Key) const
	{
		const int32* Found = Key.IsNone() ? nullptr : IndexByKey.Find(Key);
		return Found ? *Found : INDEX_NONE;
	}
	bool IsOre(int32 Index) const { return Kinds.IsValidIndex(Index) && Kinds[Index] == EKind::Ore; }
};

namespace AstrosolTerrainMaterials
{
	/** Implemented by the content registry. Loads content on first use. */
	const FAstrosolTerrainTable& Get();

	/**
	 * Implemented in AstrosolTerrainCollection.cpp. Makes sure the voxel world's material
	 * collection has every material in the table. Call on the game thread before the world is created.
	 */
	void ApplyToWorld(AVoxelWorld* VoxelWorld);
}
