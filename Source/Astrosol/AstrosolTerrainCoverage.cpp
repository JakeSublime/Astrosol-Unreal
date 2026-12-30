#include "AstrosolTerrainCoverage.h"

#include "Astrosol.h"
#include "VoxelDefinitions.h"
#include "VoxelRender/IVoxelRenderer.h"
#include "VoxelRender/VoxelProcMeshBuffers.h"
#include "VoxelRender/VoxelProceduralMeshComponent.h"
#include "VoxelWorld.h"

namespace AstrosolTerrainCoveragePrivate
{
	constexpr int32 ChunkSize = RENDER_CHUNK_SIZE;
	constexpr int32 BucketSize = ChunkSize;
	constexpr int32 MaxLod = 23;
	constexpr int32 MaxBucketsPerChunk = 64;
	constexpr int32 VertexSampleCount = 32;
	constexpr float OriginRoundTolerance = 0.05f;
	constexpr float GridEpsilon = 0.08f;

	struct FCoveredChunk
	{
		int32 MinX = 0;
		int32 MinY = 0;
		int32 MinZ = 0;
		int32 Size = ChunkSize;
		int32 LOD = 0;

		int32 MaxX() const { return MinX + Size; }
		int32 MaxY() const { return MinY + Size; }
		int32 MaxZ() const { return MinZ + Size; }

		bool ContainsXY(double X, double Y) const
		{
			return X >= static_cast<double>(MinX) && X < static_cast<double>(MaxX())
				&& Y >= static_cast<double>(MinY) && Y < static_cast<double>(MaxY());
		}

		bool ContainsZ(double Z) const
		{
			return Z >= static_cast<double>(MinZ) && Z < static_cast<double>(MaxZ());
		}

		double DistanceZ(double Z) const
		{
			if (ContainsZ(Z))
			{
				return 0.0;
			}
			if (Z < static_cast<double>(MinZ))
			{
				return static_cast<double>(MinZ) - Z;
			}
			return Z - static_cast<double>(MaxZ());
		}

		bool operator==(const FCoveredChunk& Other) const
		{
			return MinX == Other.MinX && MinY == Other.MinY && MinZ == Other.MinZ
				&& Size == Other.Size && LOD == Other.LOD;
		}
	};

	struct FMeshCache
	{
		FVector RelativeLocation = FVector::ZeroVector;
		FVector RelativeScale = FVector::OneVector;
		FBox VisibleBounds = FBox(ForceInit);
		FVector3f FirstVertex = FVector3f::ZeroVector;
		int32 VisibleSections = 0;
		int32 VisibleVertices = 0;
		FCoveredChunk Chunk;
		bool bCovered = false;
		bool bSeen = false;
	};

	int32 FloorDiv(int32 Value, int32 Divisor)
	{
		const int32 Quot = Value / Divisor;
		const int32 Rem = Value % Divisor;
		return (Rem != 0 && ((Rem < 0) != (Divisor < 0))) ? Quot - 1 : Quot;
	}

	int32 ChunkSizeAtLod(int32 LOD)
	{
		return ChunkSize << FMath::Clamp(LOD, 0, MaxLod);
	}

	bool OriginAligned(int32 Origin, int32 LOD)
	{
		const int32 Size = ChunkSizeAtLod(LOD);
		return Size > 0 && (Origin % Size) == 0;
	}

	int32 MaxAlignedLod(int32 X, int32 Y, int32 Z)
	{
		int32 LOD = 0;
		while (LOD < MaxLod
			&& OriginAligned(X, LOD + 1)
			&& OriginAligned(Y, LOD + 1)
			&& OriginAligned(Z, LOD + 1))
		{
			++LOD;
		}
		return LOD;
	}

	int32 MinLodForExtent(float Extent)
	{
		if (Extent <= static_cast<float>(ChunkSize) + 1.0f)
		{
			return 0;
		}
		const uint32 Size = static_cast<uint32>(FMath::Max(1, FMath::CeilToInt(Extent)));
		int32 LOD = 0;
		while (LOD < MaxLod && static_cast<uint32>(ChunkSizeAtLod(LOD)) + 2u < Size)
		{
			++LOD;
		}
		return LOD;
	}

	bool AxisOnGrid(float Value, float Step)
	{
		const float Nearest = FMath::RoundToFloat(Value / Step) * Step;
		return FMath::Abs(Value - Nearest) <= GridEpsilon;
	}

	int32 InferLodFromVertices(const FVoxelProcMeshBuffers& Buffers, int32 MinLod, int32 UpperLod)
	{
		const int32 NumVertices = Buffers.GetNumVertices();
		if (NumVertices <= 0)
		{
			return INDEX_NONE;
		}

		const int32 SampleCount = FMath::Min(VertexSampleCount, NumVertices);
		const int32 Stride = FMath::Max(1, NumVertices / SampleCount);

		for (int32 LOD = UpperLod; LOD >= MinLod; --LOD)
		{
			const float Step = static_cast<float>(1 << LOD);
			int32 Hits = 0;
			int32 Tested = 0;
			for (int32 Sample = 0; Sample < SampleCount; ++Sample)
			{
				// Uneven spacing, so the samples do not all land on one row of the grid.
				const int32 Index = Sample * Stride + static_cast<int32>((static_cast<uint32>(Sample) * 2654435761u >> 8) % static_cast<uint32>(Stride));
				const FVector3f Position = Buffers.VertexBuffers.PositionVertexBuffer.VertexPosition(Index);
				const int32 OnGrid = (AxisOnGrid(Position.X, Step) ? 1 : 0)
					+ (AxisOnGrid(Position.Y, Step) ? 1 : 0)
					+ (AxisOnGrid(Position.Z, Step) ? 1 : 0);
				++Tested;
				if (OnGrid >= 2)
				{
					++Hits;
				}
			}
			if (Tested > 0 && Hits * 2 >= Tested)
			{
				return LOD;
			}
		}
		return INDEX_NONE;
	}

	int32 InferLodFromExtent(const FVector& Extent, int32 MinLod, int32 UpperLod)
	{
		const float MaxExtent = FMath::Max3(Extent.X, Extent.Y, Extent.Z);
		int32 BestLod = MinLod;
		float BestError = TNumericLimits<float>::Max();
		for (int32 LOD = MinLod; LOD <= UpperLod; ++LOD)
		{
			const float Full = static_cast<float>(ChunkSizeAtLod(LOD));
			const float Error = FMath::Abs(MaxExtent - Full);
			if (Error < BestError)
			{
				BestError = Error;
				BestLod = LOD;
			}
		}
		if (BestError <= FMath::Max(2.0f, 0.15f * static_cast<float>(ChunkSizeAtLod(BestLod))))
		{
			return BestLod;
		}
		return MinLod;
	}

	bool ReadVisibleMesh(
		const UVoxelProceduralMeshComponent& Mesh,
		FBox& OutBounds,
		int32& OutSections,
		int32& OutVertices,
		const FVoxelProcMeshBuffers*& OutSampleBuffers)
	{
		OutBounds = FBox(ForceInit);
		OutSections = 0;
		OutVertices = 0;
		OutSampleBuffers = nullptr;

		Mesh.IterateSections([&](const FVoxelProcMeshSectionSettings& Settings, const FVoxelProcMeshBuffers& Buffers)
		{
			if (!Settings.bSectionVisible || Buffers.GetNumVertices() <= 0)
			{
				return;
			}
			OutBounds += Buffers.LocalBounds;
			OutVertices += Buffers.GetNumVertices();
			++OutSections;
			if (!OutSampleBuffers)
			{
				OutSampleBuffers = &Buffers;
			}
		});

		return OutSections > 0 && OutBounds.IsValid;
	}

	bool FingerprintMatches(
		const FMeshCache& Cache,
		const FVector& RelativeLocation,
		const FVector& RelativeScale,
		const FBox& VisibleBounds,
		int32 VisibleSections,
		int32 VisibleVertices,
		const FVector3f& FirstVertex)
	{
		return Cache.RelativeLocation.Equals(RelativeLocation, 0.01f)
			&& Cache.RelativeScale.Equals(RelativeScale, 0.01f)
			&& Cache.VisibleSections == VisibleSections
			&& Cache.VisibleVertices == VisibleVertices
			&& Cache.VisibleBounds.Min.Equals(VisibleBounds.Min, 0.01f)
			&& Cache.VisibleBounds.Max.Equals(VisibleBounds.Max, 0.01f)
			&& Cache.FirstVertex.Equals(FirstVertex, 0.01f);
	}
}

struct FAstrosolTerrainCoverageState
{
	TMap<TWeakObjectPtr<UVoxelProceduralMeshComponent>, AstrosolTerrainCoveragePrivate::FMeshCache> MeshCache;
	TArray<AstrosolTerrainCoveragePrivate::FCoveredChunk> Chunks;
	TMap<FIntPoint, TArray<int32>> Buckets;
	TArray<int32> LargeChunks;
	bool bAvailable = true;
	bool bLoggedRenderer = false;
	bool bLoggedMerged = false;
	bool bLoggedLod = false;
	bool bLoggedScale = false;
};

FAstrosolTerrainCoverage::FAstrosolTerrainCoverage()
	: State(MakeUnique<FAstrosolTerrainCoverageState>())
{
}

FAstrosolTerrainCoverage::~FAstrosolTerrainCoverage() = default;

bool FAstrosolTerrainCoverage::Refresh(AVoxelWorld* VoxelWorld)
{
	using namespace AstrosolTerrainCoveragePrivate;

	if (!State)
	{
		return false;
	}

	const bool bWasAvailable = State->bAvailable;
	const TArray<FCoveredChunk> PreviousChunks = State->Chunks;

	auto Finish = [&](bool bAvailableNow) -> bool
	{
		State->bAvailable = bAvailableNow;
		const bool bChanged = bWasAvailable != State->bAvailable || PreviousChunks != State->Chunks;
		return bChanged;
	};

	auto ClearCoverage = [&]()
	{
		State->MeshCache.Reset();
		State->Chunks.Reset();
		State->Buckets.Reset();
		State->LargeChunks.Reset();
	};

	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		ClearCoverage();
		return Finish(true);
	}

	if (VoxelWorld->bMergeChunks || VoxelWorld->GetRenderer().Settings.bMergeChunks)
	{
		if (!State->bLoggedMerged)
		{
			AstrosolLogFailure(
				TEXT("TerrainCoverageMerged"),
				TEXT("FAstrosolTerrainCoverage::Refresh"),
				TEXT("Chunk merging is on, so visible meshes no longer map to single terrain chunks."));
			State->bLoggedMerged = true;
		}
		ClearCoverage();
		return Finish(false);
	}

	const float VoxelSize = VoxelWorld->VoxelSize;
	if (VoxelSize <= KINDA_SMALL_NUMBER)
	{
		if (!State->bLoggedScale)
		{
			AstrosolLogFailure(
				TEXT("TerrainCoverageVoxelSize"),
				TEXT("FAstrosolTerrainCoverage::Refresh"),
				FString::Printf(TEXT("VoxelSize is %f, so mesh origins cannot be read."), VoxelSize));
			State->bLoggedScale = true;
		}
		ClearCoverage();
		return Finish(false);
	}

	const FIntVector WorldOffset = VoxelWorld->GetWorldOffset();
	const float BoundsPad = VoxelWorld->GetRenderer().Settings.BoundsExtension / VoxelSize;

	for (TPair<TWeakObjectPtr<UVoxelProceduralMeshComponent>, FMeshCache>& Pair : State->MeshCache)
	{
		Pair.Value.bSeen = false;
	}

	TArray<FCoveredChunk> NextChunks;
	bool bSawMergedExtent = false;

	VoxelWorld->GetRenderer().ApplyToAllMeshes([&](UVoxelProceduralMeshComponent& Mesh)
	{
		FBox VisibleBounds(ForceInit);
		int32 VisibleSections = 0;
		int32 VisibleVertices = 0;
		const FVoxelProcMeshBuffers* SampleBuffers = nullptr;
		if (!ReadVisibleMesh(Mesh, VisibleBounds, VisibleSections, VisibleVertices, SampleBuffers))
		{
			return;
		}

		const FVector RelativeLocation = Mesh.GetRelativeLocation();
		const FVector RelativeScale = Mesh.GetRelativeScale3D();
		const FVector3f FirstVertex = (SampleBuffers && SampleBuffers->GetNumVertices() > 0)
			? SampleBuffers->VertexBuffers.PositionVertexBuffer.VertexPosition(0)
			: FVector3f::ZeroVector;
		TWeakObjectPtr<UVoxelProceduralMeshComponent> Key(&Mesh);
		FMeshCache& Cache = State->MeshCache.FindOrAdd(Key);
		Cache.bSeen = true;

		if (Cache.bCovered && FingerprintMatches(Cache, RelativeLocation, RelativeScale, VisibleBounds, VisibleSections, VisibleVertices, FirstVertex))
		{
			NextChunks.Add(Cache.Chunk);
			return;
		}

		if (!RelativeScale.Equals(FVector(VoxelSize), 0.5f) && !State->bLoggedScale)
		{
			AstrosolLogFailure(
				TEXT("TerrainCoverageMeshScale"),
				TEXT("FAstrosolTerrainCoverage::Refresh"),
				FString::Printf(TEXT("Mesh scale is %s, expected VoxelSize %f."), *RelativeScale.ToString(), VoxelSize));
			State->bLoggedScale = true;
		}

		const FVector LocalOrigin = RelativeLocation / VoxelSize - FVector(WorldOffset);
		const int32 OriginX = FMath::RoundToInt(LocalOrigin.X);
		const int32 OriginY = FMath::RoundToInt(LocalOrigin.Y);
		const int32 OriginZ = FMath::RoundToInt(LocalOrigin.Z);
		if (FMath::Abs(LocalOrigin.X - static_cast<float>(OriginX)) > OriginRoundTolerance
			|| FMath::Abs(LocalOrigin.Y - static_cast<float>(OriginY)) > OriginRoundTolerance
			|| FMath::Abs(LocalOrigin.Z - static_cast<float>(OriginZ)) > OriginRoundTolerance)
		{
			if (!State->bLoggedLod)
			{
				AstrosolLogFailure(
					TEXT("TerrainCoverageOrigin"),
					TEXT("FAstrosolTerrainCoverage::Refresh"),
					FString::Printf(TEXT("Mesh origin %s is not on the voxel grid."), *LocalOrigin.ToString()));
				State->bLoggedLod = true;
			}
		}

		FBox TightBounds = VisibleBounds.ExpandBy(-BoundsPad);
		if (!TightBounds.IsValid)
		{
			TightBounds = VisibleBounds;
		}
		const FVector Extent = TightBounds.GetSize();
		const float MaxExtent = FMath::Max3(Extent.X, Extent.Y, Extent.Z);

		int32 MinLod = MinLodForExtent(MaxExtent);
		int32 MaxLodForOrigin = MaxAlignedLod(OriginX, OriginY, OriginZ);
		while (MaxLodForOrigin > 0)
		{
			const float Full = static_cast<float>(ChunkSizeAtLod(MaxLodForOrigin));
			if (MaxExtent <= Full + BoundsPad + 2.0f
				&& TightBounds.Min.GetMin() >= -BoundsPad - 2.0f
				&& TightBounds.Max.GetMax() <= Full + BoundsPad + 2.0f)
			{
				break;
			}
			--MaxLodForOrigin;
		}
		MinLod = FMath::Min(MinLod, MaxLodForOrigin);

		int32 LOD = INDEX_NONE;
		if (SampleBuffers)
		{
			LOD = InferLodFromVertices(*SampleBuffers, MinLod, MaxLodForOrigin);
		}
		if (LOD == INDEX_NONE)
		{
			LOD = InferLodFromExtent(Extent, MinLod, MaxLodForOrigin);
		}
		LOD = FMath::Clamp(LOD, 0, MaxLod);

		const int32 Size = ChunkSizeAtLod(LOD);
		if (MaxExtent > static_cast<float>(Size) * 1.5f + 4.0f)
		{
			bSawMergedExtent = true;
			Cache.bCovered = false;
			return;
		}

		FCoveredChunk Chunk;
		Chunk.MinX = OriginX;
		Chunk.MinY = OriginY;
		Chunk.MinZ = OriginZ;
		Chunk.Size = Size;
		Chunk.LOD = LOD;

		Cache.RelativeLocation = RelativeLocation;
		Cache.RelativeScale = RelativeScale;
		Cache.VisibleBounds = VisibleBounds;
		Cache.FirstVertex = FirstVertex;
		Cache.VisibleSections = VisibleSections;
		Cache.VisibleVertices = VisibleVertices;
		Cache.Chunk = Chunk;
		Cache.bCovered = true;
		NextChunks.Add(Chunk);
	});

	for (auto It = State->MeshCache.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !It.Value().bSeen)
		{
			It.RemoveCurrent();
		}
	}

	if (bSawMergedExtent)
	{
		if (!State->bLoggedMerged)
		{
			AstrosolLogFailure(
				TEXT("TerrainCoverageMerged"),
				TEXT("FAstrosolTerrainCoverage::Refresh"),
				TEXT("A visible mesh spans more than one aligned chunk, so coverage cannot be read."));
			State->bLoggedMerged = true;
		}
		ClearCoverage();
		return Finish(false);
	}

	NextChunks.Sort([](const FCoveredChunk& A, const FCoveredChunk& B)
	{
		if (A.MinX != B.MinX) return A.MinX < B.MinX;
		if (A.MinY != B.MinY) return A.MinY < B.MinY;
		if (A.MinZ != B.MinZ) return A.MinZ < B.MinZ;
		if (A.LOD != B.LOD) return A.LOD < B.LOD;
		return A.Size < B.Size;
	});

	if (bWasAvailable && NextChunks == PreviousChunks)
	{
		return false;
	}
	State->Chunks = MoveTemp(NextChunks);
	State->Buckets.Reset();
	State->LargeChunks.Reset();

	for (int32 Index = 0; Index < State->Chunks.Num(); ++Index)
	{
		const FCoveredChunk& Chunk = State->Chunks[Index];
		const int32 BX0 = FloorDiv(Chunk.MinX, BucketSize);
		const int32 BY0 = FloorDiv(Chunk.MinY, BucketSize);
		const int32 BX1 = FloorDiv(Chunk.MaxX() - 1, BucketSize);
		const int32 BY1 = FloorDiv(Chunk.MaxY() - 1, BucketSize);
		const int32 BucketCount = (BX1 - BX0 + 1) * (BY1 - BY0 + 1);
		if (BucketCount > MaxBucketsPerChunk)
		{
			State->LargeChunks.Add(Index);
			continue;
		}
		for (int32 BY = BY0; BY <= BY1; ++BY)
		{
			for (int32 BX = BX0; BX <= BX1; ++BX)
			{
				State->Buckets.FindOrAdd(FIntPoint(BX, BY)).Add(Index);
			}
		}
	}

	return Finish(true);
}

int32 FAstrosolTerrainCoverage::GetLOD(double X, double Y, double Z) const
{
	using namespace AstrosolTerrainCoveragePrivate;

	if (!State || !State->bAvailable)
	{
		return INDEX_NONE;
	}

	const int32 BucketX = FloorDiv(static_cast<int32>(FMath::FloorToInt64(X)), BucketSize);
	const int32 BucketY = FloorDiv(static_cast<int32>(FMath::FloorToInt64(Y)), BucketSize);
	const TArray<int32>* Bucket = State->Buckets.Find(FIntPoint(BucketX, BucketY));

	const FCoveredChunk* Best = nullptr;
	auto Consider = [&](const FCoveredChunk& Chunk)
	{
		if (!Chunk.ContainsXY(X, Y))
		{
			return;
		}
		if (!Best)
		{
			Best = &Chunk;
			return;
		}

		const bool bChunkContainsZ = Chunk.ContainsZ(Z);
		const bool bBestContainsZ = Best->ContainsZ(Z);
		if (bChunkContainsZ != bBestContainsZ)
		{
			if (bChunkContainsZ)
			{
				Best = &Chunk;
			}
			return;
		}

		const double ChunkDist = Chunk.DistanceZ(Z);
		const double BestDist = Best->DistanceZ(Z);
		if (ChunkDist < BestDist - KINDA_SMALL_NUMBER)
		{
			Best = &Chunk;
			return;
		}
		if (FMath::Abs(ChunkDist - BestDist) <= KINDA_SMALL_NUMBER && Chunk.LOD < Best->LOD)
		{
			Best = &Chunk;
		}
	};

	if (Bucket)
	{
		for (int32 Index : *Bucket)
		{
			Consider(State->Chunks[Index]);
		}
	}
	for (int32 Index : State->LargeChunks)
	{
		Consider(State->Chunks[Index]);
	}

	return Best ? Best->LOD : INDEX_NONE;
}

bool FAstrosolTerrainCoverage::IsAvailable() const
{
	return State && State->bAvailable;
}

void FAstrosolTerrainCoverage::GetCoveredRects(TArray<FIntRect>& OutRects) const
{
	OutRects.Reset();
	if (!State || !State->bAvailable)
	{
		return;
	}

	OutRects.Reserve(State->Chunks.Num());
	for (const AstrosolTerrainCoveragePrivate::FCoveredChunk& Chunk : State->Chunks)
	{
		OutRects.Add(FIntRect(Chunk.MinX, Chunk.MinY, Chunk.MaxX(), Chunk.MaxY()));
	}
}

void FAstrosolTerrainCoverage::GetCoveredChunks(TArray<FChunk>& OutChunks) const
{
	OutChunks.Reset();
	if (!State || !State->bAvailable)
	{
		return;
	}

	OutChunks.Reserve(State->Chunks.Num());
	for (const AstrosolTerrainCoveragePrivate::FCoveredChunk& Chunk : State->Chunks)
	{
		FChunk Out;
		Out.MinX = Chunk.MinX;
		Out.MinY = Chunk.MinY;
		Out.MinZ = Chunk.MinZ;
		Out.Size = Chunk.Size;
		Out.LOD = Chunk.LOD;
		OutChunks.Add(Out);
	}
}
