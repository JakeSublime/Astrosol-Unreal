#pragma once

#include "CoreMinimal.h"
#include "VoxelIntBox.h"

class AVoxelWorld;
class FAstrosolMoonGeneratorInstance;
class IAstrosolCaveOpenings;
struct FAstrosolRockSettings;
struct FAstrosolDropPodSite;
struct FAstrosolWorldLayoutState;
class FAstrosolWorldLayout;
struct FAstrosolTerrainShapers;

/**
 * Shared layout of everything placed in the world.
 *
 * The terrain generator fills this layout in InitArea, before it builds each chunk at any LOD.
 * Every system that shows or uses a world feature reads it from here.
 *
 * To add a feature type, implement IAstrosolWorldFeatureLayer and register it in
 * AstrosolWorldLayout::RegisterLayers.
 *
 * Positions are in voxels. Density above 0 is air.
 */

/** One placed thing. */
struct FAstrosolWorldFeature
{
	uint64 Key = 0;                               // stable for this seed and unique within its layer
	int32 Variant = 0;                            // meaning belongs to the layer (rocks: shape index)
	float Scale = 1.0f;
	FQuat Rotation = FQuat::Identity;
	FVector VoxelLocation = FVector::ZeroVector;
	float GroundZ = 0.0f;                         // terrain height the feature was seated on
};

/** Layer-owned contents of one cell, freed with the cell. */
struct FAstrosolShapeData
{
	virtual ~FAstrosolShapeData() = default;
};

/** Immutable result for one cell of one layer. */
struct FAstrosolWorldFeatureCell
{
	TArray<FAstrosolWorldFeature> Features;
	TSharedPtr<const FAstrosolShapeData, ESPMode::ThreadSafe> ShapeData;
};
using FAstrosolWorldFeatureCellRef = TSharedRef<const FAstrosolWorldFeatureCell, ESPMode::ThreadSafe>;
using FAstrosolWorldFeatureCellPtr = TSharedPtr<const FAstrosolWorldFeatureCell, ESPMode::ThreadSafe>;

/** What a layer may ask about the base terrain while it builds a cell. Valid only during BuildCell. */
class IAstrosolWorldTerrain
{
public:
	virtual ~IAstrosolWorldTerrain() = default;
	virtual int32 GetSeed() const = 0;
	/** Voxel XY where the player starts. */
	virtual FVector2D GetSpawnCenter() const = 0;
	/** Base terrain height, before any layer shapes it. Cheap inside the cell being built. */
	virtual float GetHeight(double X, double Y) const = 0;
	/** Cave openings for this world. Null when caves are off. Worker threads. */
	virtual const IAstrosolCaveOpenings* GetCaveOpenings() const { return nullptr; }
};

/** One kind of world feature. All methods may run on worker threads at the same time. */
class IAstrosolWorldFeatureLayer
{
public:
	virtual ~IAstrosolWorldFeatureLayer() = default;

	virtual FName GetName() const = 0;
	/** Side of one layout cell in voxels. */
	virtual int32 GetCellSize() const = 0;
	/** Coarsest terrain LOD that prepares this layer ahead of building a chunk. */
	virtual int32 GetMaxPrepareLOD() const = 0;
	/** Farthest distance from the player at which this layer is shown. Used to limit preparation and caching. */
	virtual float GetViewRange() const = 0;
	/** How far a feature can reach outside its own cell, in voxels. */
	virtual float GetOverhang() const { return 0.0f; }
	/** Base terrain heights this layer can occupy. Chunks outside the band skip it. */
	virtual void GetHeightBand(float TerrainMinZ, float TerrainMaxZ, float& OutMinZ, float& OutMaxZ) const
	{
		OutMinZ = TerrainMinZ;
		OutMaxZ = TerrainMaxZ;
	}

	/** Deterministic contents of one cell. */
	virtual void BuildCell(const IAstrosolWorldTerrain& Terrain, FIntPoint Cell, TArray<FAstrosolWorldFeature>& Out) const = 0;

	/** True when this layer changes the terrain itself, so every LOD includes it. */
	virtual bool ShapesTerrain() const { return false; }
	/** How far above the highest base terrain a shaping layer can add solid ground. */
	virtual float GetMaxRise() const { return 0.0f; }
	/** Returns the new density at Position. Density is the terrain before this feature. */
	virtual float ShapeDensity(const FAstrosolWorldFeature& Feature, const FVector& Position, float Density) const { return Density; }
	/** Returns a terrain material index to use at Position, or INDEX_NONE to keep the terrain's own. */
	virtual int32 ShapeMaterial(const FAstrosolWorldFeature& Feature, const FVector& Position) const { return INDEX_NONE; }
	/** False when this shaping layer leaves the terrain material alone. */
	virtual bool ShapesMaterial() const { return true; }
	/** True when this shaping layer is skipped entirely at this LOD. */
	virtual bool SkipShapeAtLod(int32 LOD) const { return false; }
	/** Called once, before any cell is built. */
	virtual void BindLayout(const FAstrosolWorldLayout& Layout, int32 LayerIndex, const FAstrosolMoonGeneratorInstance& Generator) {}
	/** Surface openings this layer owns, or null. */
	virtual const IAstrosolCaveOpenings* AsCaveOpenings() const { return nullptr; }
	/** Layers that keep their shapes in FAstrosolWorldFeatureCell::ShapeData return true here. */
	virtual bool UsesShapeData() const { return false; }
	virtual TSharedPtr<const FAstrosolShapeData, ESPMode::ThreadSafe> BuildShapeData(FIntPoint Cell) const { return nullptr; }
	/** Adds the shapes of one cell that touch Bounds. With bAnyOnly, stops at the first and returns true. */
	virtual bool GatherShapeData(const FAstrosolWorldFeatureCellRef& Cell, const FVoxelIntBox& Bounds, int32 LOD, bool bAnyOnly, FAstrosolTerrainShapers& Out) const { return false; }
};

/** Many shapes gathered for one area and sampled together. */
class IAstrosolShapeBatch
{
public:
	virtual ~IAstrosolShapeBatch() = default;
	virtual float ApplyDensity(const FVector& Position, float Density) const = 0;
};

/** Shaping features that touch one area. Gather once per chunk, then sample per voxel. */
struct FAstrosolTerrainShapers
{
	struct FEntry
	{
		const IAstrosolWorldFeatureLayer* Layer = nullptr;
		FAstrosolWorldFeature Feature;
	};
	TArray<FEntry> Entries;

	TSharedPtr<IAstrosolShapeBatch, ESPMode::ThreadSafe> Batch;

	bool IsEmpty() const { return Entries.Num() == 0 && !Batch.IsValid(); }
	float ApplyDensity(const FVector& Position, float Density) const;
	int32 ApplyMaterial(const FVector& Position) const;
};

/** Thread-safe layout for one world. */
class FAstrosolWorldLayout
{
public:
	FAstrosolWorldLayout(const FAstrosolMoonGeneratorInstance& Generator, const AVoxelWorld* VoxelWorld);
	~FAstrosolWorldLayout();

	/** Layout of a created voxel world, or null. Game thread. */
	static TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Find(const AVoxelWorld* VoxelWorld);

	int32 FindLayer(FName Name) const;
	int32 GetLayerCount() const;
	const IAstrosolWorldFeatureLayer* GetLayer(int32 Layer) const;
	const FAstrosolRockSettings& GetRockSettings() const;

	/** Where the drop pod lands. False when the drop pod is off. Game thread. */
	bool FindDropPodLanding(FAstrosolWorldFeature& Out) const;

	/** Contents of one cell, built on first request and then shared. Call from a worker. */
	FAstrosolWorldFeatureCellRef GetCell(int32 Layer, FIntPoint Cell) const;
	/** Contents of one cell only if already built. Never builds. Fine on the game thread. */
	FAstrosolWorldFeatureCellPtr FindCell(int32 Layer, FIntPoint Cell) const;

	/** Approximate height of the terrain mesh at a given LOD, in voxels. Call from a worker. */
	float GetHeightAtLOD(double X, double Y, int32 LOD) const;

	/** Called by the generator before a chunk is built. */
	void PrepareArea(const FVoxelIntBox& Bounds, int32 LOD) const;

	/** Game thread. Tells the layout where the player is so distant preparation and old cells are limited. */
	void SetFocus(const FVector2D& VoxelXY) const;

	/** Session record of removed features. */
	void MarkRemoved(int32 Layer, uint64 Key) const;
	bool IsRemoved(int32 Layer, uint64 Key) const;
	/** Copies the removed keys of one layer. Game thread. */
	void CopyRemoved(int32 Layer, TArray<uint64>& OutKeys) const;

	/** Surface openings of the cave layer. Null when caves are off. Thread-safe. */
	const IAstrosolCaveOpenings* GetCaveOpenings() const;

	bool HasShapers() const;
	float GetMaxRise() const;
	/** Shaping features that may touch Bounds. Removed features are left out. */
	void GatherShapers(const FVoxelIntBox& Bounds, FAstrosolTerrainShapers& Out) const;
	void GatherShapers(const FVoxelIntBox& Bounds, int32 LOD, FAstrosolTerrainShapers& Out) const;
	/** True when any shaping layer changes terrain material. */
	bool HasMaterialShapers() const;
	/** Test for GetValueRangeImpl. Very large boxes answer conservatively. */
	bool MayShapeBounds(const FVoxelIntBox& Bounds, int32 LOD) const;
	/** Unique for each layout made in this process. */
	uint64 GetSerial() const;

private:
	TUniquePtr<FAstrosolWorldLayoutState> State;
};

namespace AstrosolWorldLayout
{
	/** Every world feature type is registered here. */
	void RegisterLayers(const FAstrosolRockSettings& Rocks, const FAstrosolDropPodSite& DropPod, TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out);
}
