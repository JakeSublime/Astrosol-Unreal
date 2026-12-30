#include "AstrosolTerrainMaterials.h"

#include "Astrosol.h"
#include "Materials/MaterialInstance.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "VoxelRender/MaterialCollections/VoxelInstancedMaterialCollection.h"
#include "VoxelRender/VoxelLODMaterials.h"
#include "VoxelWorld.h"

namespace AstrosolTerrainCollection
{
	FString NormalizedMaterialPath(const FString& Path)
	{
		FString Out = Path;
		Out.TrimStartAndEndInline();
		int32 Dot = INDEX_NONE;
		if (Out.FindLastChar(TEXT('.'), Dot) && Dot > 0)
		{
			const FString Leaf = Out.Mid(Dot + 1);
			const FString Before = Out.Left(Dot);
			if (Before.EndsWith(Leaf))
			{
				Out = Before;
			}
		}
		return Out;
	}

	FString MaterialPathOf(const UMaterialInterface* Material)
	{
		if (!Material)
		{
			return FString();
		}
		return NormalizedMaterialPath(Material->GetPathName());
	}

	UMaterialInstance* LoadLayerMaterial(const FString& Path)
	{
		if (Path.IsEmpty())
		{
			return nullptr;
		}

		UMaterialInterface* Loaded = LoadObject<UMaterialInterface>(nullptr, *Path);
		if (!Loaded)
		{
			const FString Normalized = NormalizedMaterialPath(Path);
			const FString Leaf = FPackageName::GetShortName(Normalized);
			const FString WithObject = Normalized + TEXT(".") + Leaf;
			Loaded = LoadObject<UMaterialInterface>(nullptr, *WithObject);
		}
		return Cast<UMaterialInstance>(Loaded);
	}

	struct FWantedLayer
	{
		uint8 Index = 0;
		FString Path;
		FName Key;
	};

	void GatherWantedLayers(const FAstrosolTerrainTable& Table, TArray<FWantedLayer>& Out)
	{
		Out.Reset();
		const int32 Count = FMath::Min(Table.Keys.Num(), FAstrosolTerrainTable::MaxMaterials);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FAstrosolTerrainTable::EKind Kind = Table.Kinds.IsValidIndex(Index)
				? Table.Kinds[Index]
				: FAstrosolTerrainTable::EKind::None;
			if (Kind == FAstrosolTerrainTable::EKind::None)
			{
				continue;
			}
			if (!Table.MaterialPaths.IsValidIndex(Index) || Table.MaterialPaths[Index].IsEmpty())
			{
				continue;
			}

			FWantedLayer Wanted;
			Wanted.Index = static_cast<uint8>(Index);
			Wanted.Key = Table.Keys[Index];
			Wanted.Path = Table.MaterialPaths.IsValidIndex(Index) ? Table.MaterialPaths[Index] : FString();
			Out.Add(Wanted);
		}
	}

	bool CollectionMatchesTable(const UVoxelInstancedMaterialCollection& Collection, const TArray<FWantedLayer>& Wanted)
	{
		if (Collection.Layers.Num() != Wanted.Num())
		{
			return false;
		}

		for (const FWantedLayer& Layer : Wanted)
		{
			const FVoxelInstancedMaterialCollectionLayer* Found = Collection.Layers.FindByKey(static_cast<int32>(Layer.Index));
			if (!Found)
			{
				return false;
			}
			if (MaterialPathOf(Found->LayerMaterialInstance) != NormalizedMaterialPath(Layer.Path))
			{
				return false;
			}
		}
		return true;
	}

	void FillRuntimeLayers(UVoxelInstancedMaterialCollection& Collection, const TArray<FWantedLayer>& Wanted)
	{
		Collection.Layers.Reset();
		for (const FWantedLayer& WantedLayer : Wanted)
		{
			FVoxelInstancedMaterialCollectionLayer Layer;
			Layer.LayerIndex = WantedLayer.Index;
			Layer.LayerMaterialInstance = LoadLayerMaterial(WantedLayer.Path);
			if (!Layer.LayerMaterialInstance)
			{
				AstrosolLogFailure(
					TEXT("AstrosolTerrainCollection missing material"),
					TEXT("AstrosolTerrainMaterials::ApplyToWorld"),
					FString::Printf(
						TEXT("Slot %d (%s) material '%s' did not load"),
						static_cast<int32>(WantedLayer.Index),
						*WantedLayer.Key.ToString(),
						*WantedLayer.Path));
			}
			Collection.Layers.Add(Layer);
		}
	}
}

void AstrosolTerrainMaterials::ApplyToWorld(AVoxelWorld* VoxelWorld)
{
	if (!IsInGameThread())
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainCollection thread"),
			TEXT("AstrosolTerrainMaterials::ApplyToWorld"),
			TEXT("ApplyToWorld was called off the game thread"));
		return;
	}
	if (!VoxelWorld)
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainCollection world"),
			TEXT("AstrosolTerrainMaterials::ApplyToWorld"),
			TEXT("Voxel world was missing, so the material collection could not be checked"));
		return;
	}
	if (VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainCollection created"),
			TEXT("AstrosolTerrainMaterials::ApplyToWorld"),
			TEXT("Voxel world was already created, so the material collection stayed as it was"));
		return;
	}

	const FAstrosolTerrainTable& Table = AstrosolTerrainMaterials::Get();
	TArray<AstrosolTerrainCollection::FWantedLayer> Wanted;
	AstrosolTerrainCollection::GatherWantedLayers(Table, Wanted);
	if (Wanted.Num() == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainCollection empty table"),
			TEXT("AstrosolTerrainMaterials::ApplyToWorld"),
			TEXT("The terrain material table has no drawable slots, so the saved collection stayed"));
		return;
	}

	UVoxelMaterialCollectionBase* CurrentBase = VoxelWorld->MaterialCollection;
	UVoxelInstancedMaterialCollection* Current = Cast<UVoxelInstancedMaterialCollection>(CurrentBase);
	if (!Current)
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainCollection collection"),
			TEXT("AstrosolTerrainMaterials::ApplyToWorld"),
			FString::Printf(
				TEXT("Voxel world collection is %s, not an instanced moon collection"),
				CurrentBase ? *CurrentBase->GetClass()->GetName() : TEXT("missing")));
		return;
	}

	if (AstrosolTerrainCollection::CollectionMatchesTable(*Current, Wanted))
	{
		return;
	}

	// The saved MC_MoonLayers asset stays untouched. Templates already hold the
	// editor-baked 1x-4x blend instances, so a runtime copy can share that pointer.
	// Cached blend materials live on the collection instance and start empty here.
	// MultiIndex stores each slot as uint8, so indices 0..255 are valid.
	UVoxelInstancedMaterialCollection* Runtime = DuplicateObject<UVoxelInstancedMaterialCollection>(Current, VoxelWorld);
	if (!Runtime)
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainCollection copy"),
			TEXT("AstrosolTerrainMaterials::ApplyToWorld"),
			TEXT("Could not make a runtime copy of the moon material collection"));
		return;
	}

	Runtime->SetFlags(RF_Transient);
	Runtime->ClearFlags(RF_Public | RF_Standalone);
	AstrosolTerrainCollection::FillRuntimeLayers(*Runtime, Wanted);
	Runtime->InitializeCollection();

	UVoxelMaterialCollectionBase* Previous = VoxelWorld->MaterialCollection;
	VoxelWorld->MaterialCollection = Runtime;
	for (FVoxelLODMaterialCollections& Lod : VoxelWorld->LODMaterialCollections)
	{
		if (Lod.MaterialCollection == Previous)
		{
			Lod.MaterialCollection = Runtime;
		}
	}
}
