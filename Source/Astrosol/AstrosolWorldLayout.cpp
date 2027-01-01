#include "AstrosolWorldLayout.h"

#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolCaves.h"
#include "AstrosolDropPodLayout.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolMeteorLayout.h"
#include "AstrosolRockScatter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeLock.h"
#include "Misc/ScopeRWLock.h"
#include "VoxelData/VoxelData.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"
#include <atomic>

namespace AstrosolWorldLayoutImpl
{
	constexpr float HeightGatherMargin = 16.0f;
	constexpr float PrepareViewMargin = 16.0f;
	constexpr int32 MaxNonShapingCellsPerPrepare = 24;
	constexpr float EvictFocusMove = 64.0f;
	constexpr int32 MaxHeightLod = 20;
	constexpr int32 MaxExactShapeSpan = 320;
	std::atomic<uint64> NextSerial{ 1 };

	int32 FloorDiv(int32 A, int32 B)
	{
		const int32 Used = FMath::Max(B, 1);
		const int32 Quot = A / Used;
		const int32 Rem = A % Used;
		return (Rem != 0 && ((Rem < 0) != (Used < 0))) ? Quot - 1 : Quot;
	}

	int32 SafeCellSize(const IAstrosolWorldFeatureLayer& Layer)
	{
		return FMath::Max(Layer.GetCellSize(), 1);
	}

	float CellDistanceSq(FIntPoint Cell, int32 CellSize, const FVector2D& Focus)
	{
		const float MinX = static_cast<float>(Cell.X * CellSize);
		const float MinY = static_cast<float>(Cell.Y * CellSize);
		const float MaxX = MinX + static_cast<float>(CellSize);
		const float MaxY = MinY + static_cast<float>(CellSize);
		const float ClosestX = FMath::Clamp(static_cast<float>(Focus.X), MinX, MaxX);
		const float ClosestY = FMath::Clamp(static_cast<float>(Focus.Y), MinY, MaxY);
		const float Dx = static_cast<float>(Focus.X) - ClosestX;
		const float Dy = static_cast<float>(Focus.Y) - ClosestY;
		return Dx * Dx + Dy * Dy;
	}

	bool ChunkOverlapsBand(const FVoxelIntBox& Bounds, float BandMinZ, float BandMaxZ)
	{
		return static_cast<float>(Bounds.Max.Z) >= BandMinZ && static_cast<float>(Bounds.Min.Z) <= BandMaxZ;
	}

	void CollectCellsOverlapping(
		const FVoxelIntBox& Bounds,
		int32 CellSize,
		float Overhang,
		TArray<FIntPoint>& OutCells)
	{
		OutCells.Reset();
		if (!Bounds.IsValid() || CellSize <= 0)
		{
			return;
		}

		const int32 Pad = FMath::CeilToInt(FMath::Max(Overhang, 0.0f));
		const int32 MinX = Bounds.Min.X - Pad;
		const int32 MinY = Bounds.Min.Y - Pad;
		const int32 MaxX = Bounds.Max.X - 1 + Pad;
		const int32 MaxY = Bounds.Max.Y - 1 + Pad;
		const int32 MinCellX = FloorDiv(MinX, CellSize);
		const int32 MinCellY = FloorDiv(MinY, CellSize);
		const int32 MaxCellX = FloorDiv(MaxX, CellSize);
		const int32 MaxCellY = FloorDiv(MaxY, CellSize);
		for (int32 CellY = MinCellY; CellY <= MaxCellY; ++CellY)
		{
			for (int32 CellX = MinCellX; CellX <= MaxCellX; ++CellX)
			{
				OutCells.Add(FIntPoint(CellX, CellY));
			}
		}
	}

	FVector2D ReadSpawnCenter(const AVoxelWorld* VoxelWorld)
	{
		UWorld* World = VoxelWorld ? VoxelWorld->GetWorld() : nullptr;
		if (!World)
		{
			return FVector2D::ZeroVector;
		}
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			// The voxel world is still being created here, so convert by hand.
			const FVector Local = VoxelWorld->GetActorTransform().InverseTransformPosition(It->GetActorLocation())
				/ FMath::Max(VoxelWorld->VoxelSize, 1.0f);
			return FVector2D(Local.X, Local.Y);
		}
		return FVector2D::ZeroVector;
	}

	class FAstrosolLayoutTerrain : public IAstrosolWorldTerrain
	{
	public:
		FAstrosolLayoutTerrain(
			const FAstrosolMoonGeneratorInstance& InGenerator,
			FVector2D InSpawnCenter,
			FIntPoint Cell,
			int32 CellSize)
			: Generator(InGenerator)
			, SpawnCenter(InSpawnCenter)
		{
			MinX = static_cast<float>(Cell.X * CellSize) - HeightGatherMargin;
			MinY = static_cast<float>(Cell.Y * CellSize) - HeightGatherMargin;
			MaxX = static_cast<float>((Cell.X + 1) * CellSize) + HeightGatherMargin;
			MaxY = static_cast<float>((Cell.Y + 1) * CellSize) + HeightGatherMargin;
		}

		virtual int32 GetSeed() const override
		{
			return Generator.GetSeed();
		}

		virtual FVector2D GetSpawnCenter() const override
		{
			return SpawnCenter;
		}

		virtual float GetHeight(double X, double Y) const override
		{
			if (X >= static_cast<double>(MinX) && X <= static_cast<double>(MaxX)
				&& Y >= static_cast<double>(MinY) && Y <= static_cast<double>(MaxY))
			{
				// Gather on first use, so empty cells cost nothing.
				if (!bGathered)
				{
					Generator.GatherHeightArea(MinX, MinY, MaxX, MaxY, Area);
					bGathered = true;
				}
				return Generator.SampleHeightInArea(Area, static_cast<v_flt>(X), static_cast<v_flt>(Y));
			}
			return Generator.SampleHeightUncached(static_cast<v_flt>(X), static_cast<v_flt>(Y));
		}

		virtual const IAstrosolCaveOpenings* GetCaveOpenings() const override
		{
			const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Generator.GetWorldLayout();
			return Layout.IsValid() ? Layout->GetCaveOpenings() : nullptr;
		}

	private:
		const FAstrosolMoonGeneratorInstance& Generator;
		FVector2D SpawnCenter = FVector2D::ZeroVector;
		mutable FAstrosolMoonGeneratorInstance::FHeightArea Area;
		mutable bool bGathered = false;
		float MinX = 0.0f;
		float MinY = 0.0f;
		float MaxX = 0.0f;
		float MaxY = 0.0f;
	};

	struct FLayerCache
	{
		mutable FRWLock Lock;
		TMap<FIntPoint, FAstrosolWorldFeatureCellPtr> Cells;
	};
}

struct FAstrosolWorldLayoutState
{
	const FAstrosolMoonGeneratorInstance* Generator = nullptr;
	FAstrosolRockSettings Rocks;
	FAstrosolWorldFeature DropPodLanding;
	bool bHasDropPodLanding = false;
	TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>> Layers;
	mutable TArray<AstrosolWorldLayoutImpl::FLayerCache> Caches;
	FVector2D SpawnCenter = FVector2D::ZeroVector;
	mutable FCriticalSection FocusLock;
	mutable FVector2D Focus = FVector2D::ZeroVector;
	mutable FVector2D LastEvictFocus = FVector2D::ZeroVector;
	mutable bool bHasEvicted = false;
	mutable FCriticalSection RemovedLock;
	mutable TArray<TSet<uint64>> Removed;
	FAstrosolWorldFeatureCellRef EmptyCell = MakeShared<FAstrosolWorldFeatureCell, ESPMode::ThreadSafe>();
	bool bHasShapers = false;
	bool bHasMaterialShapers = false;
	const IAstrosolCaveOpenings* CaveOpenings = nullptr;
	uint64 Serial = 0;
	float MaxRise = 0.0f;
	mutable bool bLoggedInvalidLayer = false;

	bool IsValidLayer(int32 Layer) const
	{
		return Layers.IsValidIndex(Layer);
	}

	void LogInvalidLayer(int32 Layer, const TCHAR* Where) const
	{
		if (bLoggedInvalidLayer)
		{
			return;
		}
		bLoggedInvalidLayer = true;
		AstrosolLogFailure(
			TEXT("AstrosolWorldLayout invalid layer"),
			Where,
			FString::Printf(TEXT("Layer %d is outside 0..%d"), Layer, Layers.Num() - 1));
	}

	FAstrosolWorldFeatureCellRef BuildAndStore(int32 Layer, FIntPoint Cell) const
	{
		const IAstrosolWorldFeatureLayer& FeatureLayer = Layers[Layer].Get();
		const int32 CellSize = AstrosolWorldLayoutImpl::SafeCellSize(FeatureLayer);
		AstrosolWorldLayoutImpl::FAstrosolLayoutTerrain Terrain(*Generator, SpawnCenter, Cell, CellSize);
		TSharedRef<FAstrosolWorldFeatureCell, ESPMode::ThreadSafe> Built =
			MakeShared<FAstrosolWorldFeatureCell, ESPMode::ThreadSafe>();
		if (FeatureLayer.UsesShapeData())
		{
			Built->ShapeData = FeatureLayer.BuildShapeData(Cell);
		}
		else
		{
			FeatureLayer.BuildCell(Terrain, Cell, Built->Features);
		}

		AstrosolWorldLayoutImpl::FLayerCache& Cache = Caches[Layer];
		FWriteScopeLock WriteLock(Cache.Lock);
		if (const FAstrosolWorldFeatureCellPtr* Existing = Cache.Cells.Find(Cell))
		{
			if (Existing->IsValid())
			{
				return Existing->ToSharedRef();
			}
		}
		Cache.Cells.Add(Cell, Built);
		return Built;
	}

	void EvictDistantCells() const
	{
		FVector2D CurrentFocus;
		{
			FScopeLock FocusGuard(&FocusLock);
			CurrentFocus = Focus;
			if (bHasEvicted && FVector2D::Distance(CurrentFocus, LastEvictFocus) < AstrosolWorldLayoutImpl::EvictFocusMove)
			{
				return;
			}
			LastEvictFocus = CurrentFocus;
			bHasEvicted = true;
		}

		for (int32 LayerIndex = 0; LayerIndex < Layers.Num(); ++LayerIndex)
		{
			const IAstrosolWorldFeatureLayer& FeatureLayer = Layers[LayerIndex].Get();
			const int32 CellSize = AstrosolWorldLayoutImpl::SafeCellSize(FeatureLayer);
			const float ViewRange = FMath::Max(FeatureLayer.GetViewRange(), 0.0f);
			const float KeepRange = FMath::Max(ViewRange * 2.0f, ViewRange + 256.0f);
			const float KeepRangeSq = KeepRange * KeepRange;

			AstrosolWorldLayoutImpl::FLayerCache& Cache = Caches[LayerIndex];
			TArray<FIntPoint> ToRemove;
			{
				FReadScopeLock ReadLock(Cache.Lock);
				for (const TPair<FIntPoint, FAstrosolWorldFeatureCellPtr>& Pair : Cache.Cells)
				{
					if (AstrosolWorldLayoutImpl::CellDistanceSq(Pair.Key, CellSize, CurrentFocus) > KeepRangeSq)
					{
						ToRemove.Add(Pair.Key);
					}
				}
			}
			if (ToRemove.Num() == 0)
			{
				continue;
			}
			FWriteScopeLock WriteLock(Cache.Lock);
			for (const FIntPoint& Cell : ToRemove)
			{
				Cache.Cells.Remove(Cell);
			}
		}
	}
};

float FAstrosolTerrainShapers::ApplyDensity(const FVector& Position, float Density) const
{
	float Result = Density;
	for (const FEntry& Entry : Entries)
	{
		if (Entry.Layer)
		{
			Result = Entry.Layer->ShapeDensity(Entry.Feature, Position, Result);
		}
	}
	if (Batch.IsValid())
	{
		Result = Batch->ApplyDensity(Position, Result);
	}
	return Result;
}

int32 FAstrosolTerrainShapers::ApplyMaterial(const FVector& Position) const
{
	int32 Result = INDEX_NONE;
	for (const FEntry& Entry : Entries)
	{
		if (!Entry.Layer)
		{
			continue;
		}
		const int32 Shaped = Entry.Layer->ShapeMaterial(Entry.Feature, Position);
		if (Shaped != INDEX_NONE)
		{
			Result = Shaped;
		}
	}
	return Result;
}

FAstrosolWorldLayout::FAstrosolWorldLayout(const FAstrosolMoonGeneratorInstance& Generator, const AVoxelWorld* VoxelWorld)
	: State(MakeUnique<FAstrosolWorldLayoutState>())
{
	State->Generator = &Generator;
	State->Rocks = FAstrosolRockSettings::Load();
	State->SpawnCenter = AstrosolWorldLayoutImpl::ReadSpawnCenter(VoxelWorld);
	State->Rocks.SpawnClearCenter = State->SpawnCenter;
	State->Focus = State->SpawnCenter;
	State->LastEvictFocus = State->SpawnCenter;

	const FAstrosolDropPodSite DropPod = FAstrosolDropPodSite::Load();
	if (DropPod.bEnabled)
	{
		// Rocks keep clear of the landing spot, so it is settled before any rock cell exists.
		TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>> PodLayer;
		AstrosolDropPodLayout::RegisterLayers(DropPod, PodLayer);
		const FIntPoint Cell = AstrosolDropPodLayout::CellFor(State->SpawnCenter);
		AstrosolWorldLayoutImpl::FAstrosolLayoutTerrain Terrain(Generator, State->SpawnCenter, Cell, AstrosolDropPodLayout::CellSize);
		TArray<FAstrosolWorldFeature> Found;
		if (PodLayer.Num() > 0)
		{
			PodLayer[0]->BuildCell(Terrain, Cell, Found);
		}
		if (Found.Num() > 0)
		{
			State->DropPodLanding = Found[0];
			State->bHasDropPodLanding = true;
			State->Rocks.LandingClearM = DropPod.ClearRadiusM;
			State->Rocks.LandingClearCenter = FVector2D(Found[0].VoxelLocation.X, Found[0].VoxelLocation.Y);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolWorldLayout drop pod"),
				TEXT("FAstrosolWorldLayout::FAstrosolWorldLayout"),
				TEXT("The drop pod layer chose no landing spot"));
		}
	}

	AstrosolWorldLayout::RegisterLayers(State->Rocks, DropPod, State->Layers);
	State->Caches.SetNum(State->Layers.Num());
	State->Removed.SetNum(State->Layers.Num());
	State->Serial = AstrosolWorldLayoutImpl::NextSerial.fetch_add(1);
	for (int32 LayerIndex = 0; LayerIndex < State->Layers.Num(); ++LayerIndex)
	{
		IAstrosolWorldFeatureLayer& Layer = State->Layers[LayerIndex].Get();
		Layer.BindLayout(*this, LayerIndex, Generator);
		if (!State->CaveOpenings)
		{
			State->CaveOpenings = Layer.AsCaveOpenings();
		}
	}

	State->bHasShapers = false;
	State->MaxRise = 0.0f;
	for (const TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>& Layer : State->Layers)
	{
		if (Layer->GetCellSize() <= 0)
		{
			AstrosolLogFailure(
				TEXT("AstrosolWorldLayout cell size"),
				TEXT("FAstrosolWorldLayout::FAstrosolWorldLayout"),
				FString::Printf(TEXT("Layer %s has cell size %d"), *Layer->GetName().ToString(), Layer->GetCellSize()));
		}
		if (Layer->ShapesTerrain())
		{
			State->bHasShapers = true;
			State->bHasMaterialShapers |= Layer->ShapesMaterial();
			State->MaxRise = FMath::Max(State->MaxRise, Layer->GetMaxRise());
		}
	}
}

FAstrosolWorldLayout::~FAstrosolWorldLayout() = default;

TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> FAstrosolWorldLayout::Find(const AVoxelWorld* VoxelWorld)
{
	if (!VoxelWorld)
	{
		AstrosolLogFailure(
			TEXT("AstrosolWorldLayout find"),
			TEXT("FAstrosolWorldLayout::Find"),
			TEXT("VoxelWorld was null"));
		return nullptr;
	}
	if (!VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolWorldLayout find"),
			TEXT("FAstrosolWorldLayout::Find"),
			TEXT("VoxelWorld was not created"));
		return nullptr;
	}

	const FVoxelGeneratorInstance& Instance = VoxelWorld->GetData().Generator.Get();
	if (!Instance.Class || !Instance.Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
	{
		return nullptr;
	}

	const FAstrosolMoonGeneratorInstance& Moon = static_cast<const FAstrosolMoonGeneratorInstance&>(Instance);
	return Moon.GetWorldLayout();
}

int32 FAstrosolWorldLayout::GetLayerCount() const
{
	return State ? State->Layers.Num() : 0;
}

int32 FAstrosolWorldLayout::FindLayer(FName Name) const
{
	for (int32 Index = 0; Index < State->Layers.Num(); ++Index)
	{
		if (State->Layers[Index]->GetName() == Name)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

const IAstrosolWorldFeatureLayer* FAstrosolWorldLayout::GetLayer(int32 Layer) const
{
	if (!State->IsValidLayer(Layer))
	{
		State->LogInvalidLayer(Layer, TEXT("FAstrosolWorldLayout::GetLayer"));
		return nullptr;
	}
	return &State->Layers[Layer].Get();
}

const FAstrosolRockSettings& FAstrosolWorldLayout::GetRockSettings() const
{
	return State->Rocks;
}

bool FAstrosolWorldLayout::FindDropPodLanding(FAstrosolWorldFeature& Out) const
{
	if (!State->bHasDropPodLanding)
	{
		return false;
	}
	Out = State->DropPodLanding;
	return true;
}

FAstrosolWorldFeatureCellRef FAstrosolWorldLayout::GetCell(int32 Layer, FIntPoint Cell) const
{
	if (!State->IsValidLayer(Layer))
	{
		State->LogInvalidLayer(Layer, TEXT("FAstrosolWorldLayout::GetCell"));
		return State->EmptyCell;
	}

	{
		FReadScopeLock ReadLock(State->Caches[Layer].Lock);
		if (const FAstrosolWorldFeatureCellPtr* Found = State->Caches[Layer].Cells.Find(Cell))
		{
			if (Found->IsValid())
			{
				return Found->ToSharedRef();
			}
		}
	}

	return State->BuildAndStore(Layer, Cell);
}

FAstrosolWorldFeatureCellPtr FAstrosolWorldLayout::FindCell(int32 Layer, FIntPoint Cell) const
{
	if (!State->IsValidLayer(Layer))
	{
		State->LogInvalidLayer(Layer, TEXT("FAstrosolWorldLayout::FindCell"));
		return State->EmptyCell;
	}

	FReadScopeLock ReadLock(State->Caches[Layer].Lock);
	if (const FAstrosolWorldFeatureCellPtr* Found = State->Caches[Layer].Cells.Find(Cell))
	{
		return *Found;
	}
	return nullptr;
}

float FAstrosolWorldLayout::GetHeightAtLOD(double X, double Y, int32 LOD) const
{
	if (!State->Generator)
	{
		AstrosolLogFailure(
			TEXT("AstrosolWorldLayout height"),
			TEXT("FAstrosolWorldLayout::GetHeightAtLOD"),
			TEXT("Generator pointer was null"));
		return 0.0f;
	}

	if (LOD <= 0)
	{
		return State->Generator->SampleHeightUncached(static_cast<v_flt>(X), static_cast<v_flt>(Y));
	}

	int32 SafeLod = LOD;
	if (SafeLod > AstrosolWorldLayoutImpl::MaxHeightLod)
	{
		static bool bLoggedLod = false;
		if (!bLoggedLod)
		{
			bLoggedLod = true;
			AstrosolLogFailure(
				TEXT("AstrosolWorldLayout height LOD"),
				TEXT("FAstrosolWorldLayout::GetHeightAtLOD"),
				FString::Printf(TEXT("LOD %d is above %d. Height sampling clamped the LOD step."), LOD, AstrosolWorldLayoutImpl::MaxHeightLod));
		}
		SafeLod = AstrosolWorldLayoutImpl::MaxHeightLod;
	}

	const double Step = static_cast<double>(1 << SafeLod);
	const double GridX = FMath::FloorToDouble(X / Step) * Step;
	const double GridY = FMath::FloorToDouble(Y / Step) * Step;
	const float H00 = State->Generator->SampleHeightUncached(static_cast<v_flt>(GridX), static_cast<v_flt>(GridY));
	const float H10 = State->Generator->SampleHeightUncached(static_cast<v_flt>(GridX + Step), static_cast<v_flt>(GridY));
	const float H01 = State->Generator->SampleHeightUncached(static_cast<v_flt>(GridX), static_cast<v_flt>(GridY + Step));
	const float H11 = State->Generator->SampleHeightUncached(static_cast<v_flt>(GridX + Step), static_cast<v_flt>(GridY + Step));
	const float Tx = static_cast<float>((X - GridX) / Step);
	const float Ty = static_cast<float>((Y - GridY) / Step);
	const float Hx0 = FMath::Lerp(H00, H10, Tx);
	const float Hx1 = FMath::Lerp(H01, H11, Tx);
	return FMath::Lerp(Hx0, Hx1, Ty);
}

void FAstrosolWorldLayout::PrepareArea(const FVoxelIntBox& Bounds, int32 LOD) const
{
	if (!State->Generator || !Bounds.IsValid())
	{
		return;
	}

	float TerrainMinZ = 0.0f;
	float TerrainMaxZ = 0.0f;
	State->Generator->GetHeightLimits(TerrainMinZ, TerrainMaxZ);

	FVector2D CurrentFocus;
	{
		FScopeLock FocusGuard(&State->FocusLock);
		CurrentFocus = State->Focus;
	}

	int32 BuiltNonShaping = 0;
	TArray<FIntPoint> Cells;
	// Later layers are the larger features, so they get the budget first.
	for (int32 LayerIndex = State->Layers.Num() - 1; LayerIndex >= 0; --LayerIndex)
	{
		const IAstrosolWorldFeatureLayer& FeatureLayer = State->Layers[LayerIndex].Get();
		if (LOD > FeatureLayer.GetMaxPrepareLOD())
		{
			continue;
		}

		float BandMinZ = TerrainMinZ;
		float BandMaxZ = TerrainMaxZ;
		FeatureLayer.GetHeightBand(TerrainMinZ, TerrainMaxZ, BandMinZ, BandMaxZ);
		if (!AstrosolWorldLayoutImpl::ChunkOverlapsBand(Bounds, BandMinZ, BandMaxZ))
		{
			continue;
		}

		const int32 CellSize = AstrosolWorldLayoutImpl::SafeCellSize(FeatureLayer);
		const bool bShaping = FeatureLayer.ShapesTerrain();
		const float ViewLimit = FMath::Max(FeatureLayer.GetViewRange(), 0.0f)
			+ FMath::Max(FeatureLayer.GetOverhang(), 0.0f)
			+ AstrosolWorldLayoutImpl::PrepareViewMargin;
		if (bShaping)
		{
			AstrosolWorldLayoutImpl::CollectCellsOverlapping(Bounds, CellSize, FeatureLayer.GetOverhang(), Cells);
		}
		else
		{
			if (BuiltNonShaping >= AstrosolWorldLayoutImpl::MaxNonShapingCellsPerPrepare)
			{
				continue;
			}
			const FVoxelIntBox View(
				FIntVector(FMath::FloorToInt32(CurrentFocus.X - ViewLimit), FMath::FloorToInt32(CurrentFocus.Y - ViewLimit), Bounds.Min.Z),
				FIntVector(FMath::CeilToInt32(CurrentFocus.X + ViewLimit), FMath::CeilToInt32(CurrentFocus.Y + ViewLimit), Bounds.Max.Z));
			AstrosolWorldLayoutImpl::CollectCellsOverlapping(Bounds.Overlap(View), CellSize, 0.0f, Cells);
		}
		const float ViewLimitSq = ViewLimit * ViewLimit;

		for (const FIntPoint& Cell : Cells)
		{
			if (!bShaping)
			{
				if (AstrosolWorldLayoutImpl::CellDistanceSq(Cell, CellSize, CurrentFocus) > ViewLimitSq)
				{
					continue;
				}
				if (BuiltNonShaping >= AstrosolWorldLayoutImpl::MaxNonShapingCellsPerPrepare)
				{
					break;
				}
				if (FindCell(LayerIndex, Cell).IsValid())
				{
					continue;
				}
				GetCell(LayerIndex, Cell);
				++BuiltNonShaping;
			}
			else
			{
				GetCell(LayerIndex, Cell);
			}
		}
	}
}

void FAstrosolWorldLayout::SetFocus(const FVector2D& VoxelXY) const
{
	{
		FScopeLock FocusGuard(&State->FocusLock);
		State->Focus = VoxelXY;
	}
	State->EvictDistantCells();
}

void FAstrosolWorldLayout::MarkRemoved(int32 Layer, uint64 Key) const
{
	if (!State->IsValidLayer(Layer))
	{
		State->LogInvalidLayer(Layer, TEXT("FAstrosolWorldLayout::MarkRemoved"));
		return;
	}
	FScopeLock RemovedGuard(&State->RemovedLock);
	State->Removed[Layer].Add(Key);
}

bool FAstrosolWorldLayout::IsRemoved(int32 Layer, uint64 Key) const
{
	if (!State->IsValidLayer(Layer))
	{
		State->LogInvalidLayer(Layer, TEXT("FAstrosolWorldLayout::IsRemoved"));
		return false;
	}
	FScopeLock RemovedGuard(&State->RemovedLock);
	return State->Removed[Layer].Contains(Key);
}

void FAstrosolWorldLayout::CopyRemoved(int32 Layer, TArray<uint64>& OutKeys) const
{
	OutKeys.Reset();
	if (!State->IsValidLayer(Layer))
	{
		State->LogInvalidLayer(Layer, TEXT("FAstrosolWorldLayout::CopyRemoved"));
		return;
	}
	FScopeLock RemovedGuard(&State->RemovedLock);
	OutKeys = State->Removed[Layer].Array();
}

const IAstrosolCaveOpenings* FAstrosolWorldLayout::GetCaveOpenings() const
{
	return State->CaveOpenings;
}

bool FAstrosolWorldLayout::HasShapers() const
{
	return State->bHasShapers;
}

bool FAstrosolWorldLayout::HasMaterialShapers() const
{
	return State->bHasMaterialShapers;
}

uint64 FAstrosolWorldLayout::GetSerial() const
{
	return State->Serial;
}

float FAstrosolWorldLayout::GetMaxRise() const
{
	return State->MaxRise;
}

void FAstrosolWorldLayout::GatherShapers(const FVoxelIntBox& Bounds, FAstrosolTerrainShapers& Out) const
{
	GatherShapers(Bounds, 0, Out);
}

void FAstrosolWorldLayout::GatherShapers(const FVoxelIntBox& Bounds, int32 LOD, FAstrosolTerrainShapers& Out) const
{
	Out.Entries.Reset();
	Out.Batch.Reset();
	if (!State->bHasShapers || !Bounds.IsValid())
	{
		return;
	}

	float TerrainMinZ = 0.0f;
	float TerrainMaxZ = 0.0f;
	State->Generator->GetHeightLimits(TerrainMinZ, TerrainMaxZ);

	TArray<FIntPoint> Cells;
	for (int32 LayerIndex = 0; LayerIndex < State->Layers.Num(); ++LayerIndex)
	{
		const IAstrosolWorldFeatureLayer& FeatureLayer = State->Layers[LayerIndex].Get();
		if (!FeatureLayer.ShapesTerrain() || FeatureLayer.SkipShapeAtLod(LOD))
		{
			continue;
		}
		const bool bShapeData = FeatureLayer.UsesShapeData();
		if (bShapeData)
		{
			float BandMinZ = TerrainMinZ;
			float BandMaxZ = TerrainMaxZ;
			FeatureLayer.GetHeightBand(TerrainMinZ, TerrainMaxZ, BandMinZ, BandMaxZ);
			if (!AstrosolWorldLayoutImpl::ChunkOverlapsBand(Bounds, BandMinZ, BandMaxZ))
			{
				continue;
			}
		}

		const int32 CellSize = AstrosolWorldLayoutImpl::SafeCellSize(FeatureLayer);
		AstrosolWorldLayoutImpl::CollectCellsOverlapping(Bounds, CellSize, FeatureLayer.GetOverhang(), Cells);
		for (const FIntPoint& Cell : Cells)
		{
			const FAstrosolWorldFeatureCellRef Built = GetCell(LayerIndex, Cell);
			if (bShapeData)
			{
				FeatureLayer.GatherShapeData(Built, Bounds, LOD, false, Out);
				continue;
			}
			for (const FAstrosolWorldFeature& Feature : Built->Features)
			{
				if (IsRemoved(LayerIndex, Feature.Key))
				{
					continue;
				}
				FAstrosolTerrainShapers::FEntry& Entry = Out.Entries.AddDefaulted_GetRef();
				Entry.Layer = &FeatureLayer;
				Entry.Feature = Feature;
			}
		}
	}
}

bool FAstrosolWorldLayout::MayShapeBounds(const FVoxelIntBox& Bounds, int32 LOD) const
{
	if (!State->bHasShapers || !Bounds.IsValid())
	{
		return false;
	}

	const bool bLarge = Bounds.Max.X - Bounds.Min.X > AstrosolWorldLayoutImpl::MaxExactShapeSpan
		|| Bounds.Max.Y - Bounds.Min.Y > AstrosolWorldLayoutImpl::MaxExactShapeSpan;
	float TerrainMinZ = 0.0f;
	float TerrainMaxZ = 0.0f;
	State->Generator->GetHeightLimits(TerrainMinZ, TerrainMaxZ);

	TArray<FIntPoint> Cells;
	FAstrosolTerrainShapers Unused;
	for (int32 LayerIndex = 0; LayerIndex < State->Layers.Num(); ++LayerIndex)
	{
		const IAstrosolWorldFeatureLayer& FeatureLayer = State->Layers[LayerIndex].Get();
		if (!FeatureLayer.ShapesTerrain() || FeatureLayer.SkipShapeAtLod(LOD))
		{
			continue;
		}
		if (!FeatureLayer.UsesShapeData())
		{
			return true;
		}
		float BandMinZ = TerrainMinZ;
		float BandMaxZ = TerrainMaxZ;
		FeatureLayer.GetHeightBand(TerrainMinZ, TerrainMaxZ, BandMinZ, BandMaxZ);
		if (!AstrosolWorldLayoutImpl::ChunkOverlapsBand(Bounds, BandMinZ, BandMaxZ))
		{
			continue;
		}
		if (bLarge)
		{
			return true;
		}
		AstrosolWorldLayoutImpl::CollectCellsOverlapping(
			Bounds, AstrosolWorldLayoutImpl::SafeCellSize(FeatureLayer), FeatureLayer.GetOverhang(), Cells);
		for (const FIntPoint& Cell : Cells)
		{
			if (FeatureLayer.GatherShapeData(GetCell(LayerIndex, Cell), Bounds, LOD, true, Unused))
			{
				return true;
			}
		}
	}
	return false;
}

void AstrosolWorldLayout::RegisterLayers(
	const FAstrosolRockSettings& Rocks,
	const FAstrosolDropPodSite& DropPod,
	TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out)
{
	AstrosolRockScatter::RegisterLayers(Rocks, Out);
	AstrosolMeteorLayout::RegisterLayers(Out);
	AstrosolDropPodLayout::RegisterLayers(DropPod, Out);
	AstrosolCaves::RegisterLayers(FAstrosolCaveSettings::Load(), Rocks, Out);
}
