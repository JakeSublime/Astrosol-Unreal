#include "AstrosolDustMap.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelItemStack.h"

#include "Async/ParallelFor.h"
#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolTerrainCoverage.h"
#include "AstrosolTerrainShadow.h"
#include "AstrosolWorldLayout.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Tasks/Task.h"
#include "VoxelData/VoxelData.h"
#include "VoxelData/VoxelDataLock.h"
#include "VoxelIntBox.h"
#include "VoxelWorld.h"

#include <atomic>

struct FAstrosolDustEase
{
	int32 Size = 0;
	double TexelCm = 200.0;
	FVector2D OriginCm = FVector2D::ZeroVector;
	TArray<float> HeightM;
	TArray<float> Sun;
	TArray<float> Giant;
	TArray<float> TargetSun;
	TArray<float> TargetGiant;
	TArray<float> Cover;
	bool bSunBuilt = false;
	bool bGiantBuilt = false;
	FVector BuiltSun = FVector::ZeroVector;
	FVector BuiltGiant = FVector::ZeroVector;
	bool bHasMap = false;
};

struct FAstrosolDustMapJob
{
	UE::Tasks::FTask Task;
	std::atomic<bool> bCancel{ false };

	bool bNear = false;
	bool bFar = false;
	bool bFarHeights = false;
	bool bBadHeight = false;
	bool bForceSweep = false;
	double MinDirectionDot = 0.99999;
	float FadeDt = 0.0f;
	float FadeSeconds = 10.0f;

	FVector RefCm = FVector::ZeroVector;
	FVector TowardSun = FVector::UpVector;
	FVector TowardGiant = FVector::UpVector;
	bool bSunActive = false;
	bool bGiantActive = false;

	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> NearHeights;
	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TVoxelSharedPtr<FVoxelData> VoxelData;
	FTransform VoxelToWorld = FTransform::Identity;
	FVector WorldOffset = FVector::ZeroVector;
	double VoxelSize = 100.0;

	int32 FarSize = 256;
	double FarTexelCm = 3200.0;
	FVector2D FarOriginCm = FVector2D::ZeroVector;
	TArray<float> FarHeightsM;

	bool bCoverageAvailable = false;
	TArray<FIntRect> CoveredRects;
	FVoxelIntBox WorldBounds;

	bool bFollowDigs = false;
	bool bDigsDirty = false;
	FBox DigWorldBox = FBox(ForceInit);
	TMap<FIntPoint, float> DigOverridesM;

	float BiasM = 0.15f;
	float EdgeBlurM = 4.0f;
	float DigMatchM = 0.45f;

	FAstrosolDustEase NearEase;
	FAstrosolDustEase FarEase;
	bool bNearSettled = true;
	bool bFarSettled = true;

	TSharedPtr<FAstrosolDustField, ESPMode::ThreadSafe> NearField;
	TSharedPtr<FAstrosolDustField, ESPMode::ThreadSafe> FarField;
};

struct FAstrosolDustMapState
{
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TUniquePtr<FAstrosolTerrainCoverage> Coverage;
	TSharedPtr<FAstrosolDustMapJob, ESPMode::ThreadSafe> Job;
	TSharedPtr<FAstrosolDustMapJob, ESPMode::ThreadSafe> FarHeightJob;

	FVector RefCm = FVector::ZeroVector;
	FAstrosolDustEase NearEase;
	FAstrosolDustEase FarEase;
	TArray<float> FarHeightsM;
	bool bFarHeightsReady = false;
	bool bFarHeightFailed = false;
	int32 FarSize = 256;
	double FarTexelCm = 3200.0;
	FVector2D FarOriginCm = FVector2D::ZeroVector;
	FVector2D FarCenterCm = FVector2D::ZeroVector;
	double FarExtentCm = 819200.0;
	bool bFarCapped = false;
	bool bNearSettled = false;
	bool bFarSettled = false;
	bool bNearPublished = false;

	TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe> PendingNear;
	TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe> PendingFar;
	TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe> InstalledNear;
	TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe> InstalledFar;

	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> LastHeights;
	FVector LastSun = FVector::UpVector;
	FVector LastGiant = FVector::UpVector;
	bool bLastSunActive = false;
	bool bLastGiantActive = false;
	float LastFadeSeconds = 10.0f;

	TMap<FIntPoint, float> DigOverridesM;
	TArray<FVector> PendingDigs;
	FBox PendingDigBox = FBox(ForceInit);
	bool bDigsDirty = false;

	TArray<FIntRect> CoveredRects;
	bool bCoverageAvailable = false;
	bool bCoverageDirty = true;

	float SecondsSinceJob = 0.0f;
	float SecondsSinceCoverage = 0.0f;
	float JobPeriod = 0.25f;
	float CoveragePeriod = 0.67f;
	double MinDirectionDot = 0.99999;
	float EdgeBlurM = 4.0f;
	float BiasM = 0.15f;
	bool bFollowDigs = true;
	bool bDisabled = false;
	bool bLoggedGenerator = false;
	bool bLoggedHeights = false;
	bool bLoggedFarHeights = false;
	bool bShutdown = false;
	float FarHeightRetrySeconds = 0.0f;
};

namespace AstrosolDustMap
{
	constexpr int32 TileSize = 16;
	constexpr float CoverageHz = 1.5f;
	constexpr float FarCapCm = 1600000.0f;
	constexpr float FarRecenterCm = 200000.0f;
	constexpr float DigExpandCm = 200.0f;
	constexpr float DigSearchDownM = 48.0f;
	constexpr float DigSearchUpM = 8.0f;

	void LogOnce(bool& bFlag, const TCHAR* Name, const TCHAR* Where, const FString& Why)
	{
		if (bFlag)
		{
			return;
		}
		bFlag = true;
		AstrosolLogFailure(Name, Where, Why);
	}

	FVector VoxelToWorldCm(const FAstrosolDustMapJob& Job, const FVector& Voxel)
	{
		return Job.VoxelToWorld.TransformPosition((Voxel + Job.WorldOffset) * Job.VoxelSize);
	}

	FVector WorldToVoxel(const FAstrosolDustMapJob& Job, const FVector& WorldCm)
	{
		return Job.VoxelToWorld.InverseTransformPosition(WorldCm) / Job.VoxelSize - Job.WorldOffset;
	}

	float HeightMFromWorldZ(const FAstrosolDustMapJob& Job, double WorldZ)
	{
		return static_cast<float>((WorldZ - Job.RefCm.Z) * 0.01);
	}

	const IAstrosolCaveOpenings* CaveOpeningsOf(const FAstrosolMoonGeneratorInstance* Generator)
	{
		if (!Generator)
		{
			return nullptr;
		}
		const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Generator->GetWorldLayout();
		return Layout.IsValid() ? Layout->GetCaveOpenings() : nullptr;
	}

	/** Same walk as FindTopSolid, over generated terrain only. */
	bool FindGeneratedTop(FVoxelData& Data, const FVoxelIntBox& Bounds, int32 X, int32 Y, float& OutZ)
	{
		const int32 ZTop = Bounds.Max.Z - 1;
		float Above = 1.0f;
		for (int32 Z = ZTop; Z >= Bounds.Min.Z; --Z)
		{
			const FVoxelValue Value(Data.Generator->GetValue(X, Y, Z, 0, FVoxelItemStack::Empty));
			const float Here = Value.ToFloat();
			if (!Value.IsEmpty())
			{
				const float Span = Above - Here;
				OutZ = static_cast<float>(Z) + (Z < ZTop && Span > 1.0e-4f ? FMath::Clamp(-Here / Span, 0.0f, 1.0f) : 0.5f);
				return true;
			}
			Above = Here;
		}
		return false;
	}

	void WorldBoundsXYCm(const FAstrosolDustMapJob& Job, FVector2D& OutMin, FVector2D& OutMax)
	{
		const FVoxelIntBox& Bounds = Job.WorldBounds;
		const FVector Corners[4] = {
			VoxelToWorldCm(Job, FVector(Bounds.Min.X, Bounds.Min.Y, 0.0)),
			VoxelToWorldCm(Job, FVector(Bounds.Max.X, Bounds.Min.Y, 0.0)),
			VoxelToWorldCm(Job, FVector(Bounds.Min.X, Bounds.Max.Y, 0.0)),
			VoxelToWorldCm(Job, FVector(Bounds.Max.X, Bounds.Max.Y, 0.0))
		};
		OutMin = FVector2D(Corners[0].X, Corners[0].Y);
		OutMax = OutMin;
		for (int32 Index = 1; Index < 4; ++Index)
		{
			OutMin.X = FMath::Min(OutMin.X, Corners[Index].X);
			OutMin.Y = FMath::Min(OutMin.Y, Corners[Index].Y);
			OutMax.X = FMath::Max(OutMax.X, Corners[Index].X);
			OutMax.Y = FMath::Max(OutMax.Y, Corners[Index].Y);
		}
	}

	bool SameGrid(const FAstrosolDustEase& Ease, int32 Size, double TexelCm, const FVector2D& OriginCm)
	{
		return Ease.bHasMap
			&& Ease.Size == Size
			&& FMath::IsNearlyEqual(Ease.TexelCm, TexelCm, 0.01)
			&& Ease.OriginCm.Equals(OriginCm, 0.5);
	}

	void CarryEase(FAstrosolDustEase& Ease, int32 Size, double TexelCm, const FVector2D& OriginCm)
	{
		TArray<float> OldSun = MoveTemp(Ease.Sun);
		TArray<float> OldGiant = MoveTemp(Ease.Giant);
		TArray<float> OldTargetSun = MoveTemp(Ease.TargetSun);
		TArray<float> OldTargetGiant = MoveTemp(Ease.TargetGiant);
		const int32 OldSize = Ease.Size;
		const double OldTexel = Ease.TexelCm;
		const FVector2D OldOrigin = Ease.OriginCm;
		const bool bHad = Ease.bHasMap && OldSize > 0 && OldSun.Num() == OldSize * OldSize;

		Ease.Size = Size;
		Ease.TexelCm = TexelCm;
		Ease.OriginCm = OriginCm;
		const int32 Count = Size * Size;
		Ease.HeightM.SetNumUninitialized(Count);
		Ease.Sun.SetNumUninitialized(Count);
		Ease.Giant.SetNumUninitialized(Count);
		Ease.TargetSun.Reset();
		Ease.TargetGiant.Reset();
		Ease.TargetSun.SetNumZeroed(Count);
		Ease.TargetGiant.SetNumZeroed(Count);
		Ease.Cover.SetNumZeroed(Count);

		const int32 ShiftX = bHad ? FMath::RoundToInt32((OriginCm.X - OldOrigin.X) / TexelCm) : 0;
		const int32 ShiftY = bHad ? FMath::RoundToInt32((OriginCm.Y - OldOrigin.Y) / TexelCm) : 0;
		const bool bAligned = bHad && FMath::IsNearlyEqual(OldTexel, TexelCm, 0.01);

		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const int32 Index = Y * Size + X;
				const int32 OldX = X + ShiftX;
				const int32 OldY = Y + ShiftY;
				if (bAligned && OldX >= 0 && OldY >= 0 && OldX < OldSize && OldY < OldSize)
				{
					const int32 OldIndex = OldY * OldSize + OldX;
					Ease.Sun[Index] = OldSun[OldIndex];
					Ease.Giant[Index] = OldGiant[OldIndex];
					Ease.TargetSun[Index] = OldTargetSun.IsValidIndex(OldIndex) ? OldTargetSun[OldIndex] : OldSun[OldIndex];
					Ease.TargetGiant[Index] = OldTargetGiant.IsValidIndex(OldIndex) ? OldTargetGiant[OldIndex] : OldGiant[OldIndex];
				}
				else
				{
					Ease.Sun[Index] = -1.0f;
					Ease.Giant[Index] = -1.0f;
				}
			}
		}
		Ease.bHasMap = true;
	}

	void FillNearHeights(FAstrosolDustMapJob& Job, FAstrosolDustEase& Ease)
	{
		const FAstrosolTerrainHeights& Map = *Job.NearHeights;
		const int32 Size = Map.Size;
		const FVector2D OriginCm(Map.Origin.X, Map.Origin.Y);
		if (!SameGrid(Ease, Size, Map.TexelCm, OriginCm))
		{
			CarryEase(Ease, Size, Map.TexelCm, OriginCm);
		}
		else if (Ease.HeightM.Num() != Size * Size)
		{
			Ease.HeightM.SetNumUninitialized(Size * Size);
		}

		for (int32 Index = 0; Index < Size * Size; ++Index)
		{
			const float HeightCm = Map.Values.IsValidIndex(Index) ? Map.Values[Index] : 0.0f;
			float HeightM = HeightMFromWorldZ(Job, Map.Origin.Z + HeightCm);
			if (!FMath::IsFinite(HeightM))
			{
				Job.bBadHeight = true;
				HeightM = 0.0f;
			}
			Ease.HeightM[Index] = HeightM;
		}
	}

	void BuildFarHeights(FAstrosolDustMapJob& Job)
	{
		const int32 Size = Job.FarSize;
		Job.FarHeightsM.SetNumZeroed(Size * Size);
		if (!Job.Generator)
		{
			Job.bBadHeight = true;
			return;
		}

		const double StepVoxels = Job.FarTexelCm / Job.VoxelSize;
		const float MinFeature = static_cast<float>(StepVoxels);
		const int32 Tiles = FMath::DivideAndRoundUp(Size, TileSize);
		ParallelFor(Tiles * Tiles, [&](int32 Tile)
		{
			if (Job.bCancel.load(std::memory_order_relaxed))
			{
				return;
			}
			const int32 X0 = (Tile % Tiles) * TileSize;
			const int32 Y0 = (Tile / Tiles) * TileSize;
			const int32 CountX = FMath::Min(TileSize, Size - X0);
			const int32 CountY = FMath::Min(TileSize, Size - Y0);
			const FVector First(
				Job.FarOriginCm.X + (X0 + 0.5) * Job.FarTexelCm,
				Job.FarOriginCm.Y + (Y0 + 0.5) * Job.FarTexelCm,
				Job.RefCm.Z);
			const FVector Local = WorldToVoxel(Job, First);
			float Grid[TileSize * TileSize];
			Job.Generator->SampleHeightGridCoarse(Local.X, Local.Y, StepVoxels, CountX, CountY, MinFeature, Grid);
			if (const IAstrosolCaveOpenings* Openings = CaveOpeningsOf(Job.Generator.Get()))
			{
				Openings->LowerHeights(Local.X, Local.Y, StepVoxels, CountX, CountY, MinFeature, Grid);
			}
			for (int32 Y = 0; Y < CountY; ++Y)
			{
				for (int32 X = 0; X < CountX; ++X)
				{
					const FVector Surface(Local.X + X * StepVoxels, Local.Y + Y * StepVoxels, Grid[Y * CountX + X]);
					Job.FarHeightsM[(Y0 + Y) * Size + X0 + X] = HeightMFromWorldZ(Job, VoxelToWorldCm(Job, Surface).Z);
				}
			}
		}, EParallelForFlags::BackgroundPriority);

		for (float& Value : Job.FarHeightsM)
		{
			if (!FMath::IsFinite(Value))
			{
				Job.bBadHeight = true;
				Value = 0.0f;
			}
		}
	}

	void ApplyFarHeights(FAstrosolDustMapJob& Job, FAstrosolDustEase& Ease)
	{
		const int32 Size = Job.FarSize;
		if (!SameGrid(Ease, Size, Job.FarTexelCm, Job.FarOriginCm))
		{
			CarryEase(Ease, Size, Job.FarTexelCm, Job.FarOriginCm);
		}
		const int32 Count = Size * Size;
		if (Job.FarHeightsM.Num() != Count)
		{
			Job.bBadHeight = true;
			Ease.HeightM.SetNumZeroed(Count);
			return;
		}
		Ease.HeightM = Job.FarHeightsM;
	}

	/** Height in voxels where the column's topmost solid meets the air. */
	bool FindTopSolid(FVoxelData& Data, const FVoxelIntBox& Bounds, int32 X, int32 Y, int32 ZTop, int32 ZBottom, float& OutZ)
	{
		ZTop = FMath::Min(ZTop, Bounds.Max.Z - 1);
		ZBottom = FMath::Max(ZBottom, Bounds.Min.Z);
		float Above = 1.0f;
		for (int32 Z = ZTop; Z >= ZBottom; --Z)
		{
			const FVoxelValue Value = Data.GetValue(X, Y, Z, 0);
			const float Here = Value.ToFloat();
			if (!Value.IsEmpty())
			{
				const float Span = Above - Here;
				OutZ = static_cast<float>(Z) + (Z < ZTop && Span > 1.0e-4f ? FMath::Clamp(-Here / Span, 0.0f, 1.0f) : 0.5f);
				return true;
			}
			Above = Here;
		}
		return false;
	}

	/**
	 * One dig is about one voxel, smaller than a 2 m cell. Each voxel column in the cell is
	 * compared with its own generated height, and the cell moves by the deepest change found.
	 * A tunnel under an intact roof leaves every column unchanged.
	 */
	void ApplyDigs(FAstrosolDustMapJob& Job, FAstrosolDustEase& Ease)
	{
		if (!Job.bFollowDigs || !Job.VoxelData.IsValid() || Ease.Size <= 0)
		{
			return;
		}

		const int32 Size = Ease.Size;
		const double TexelCm = Ease.TexelCm;
		FVoxelData& Data = *Job.VoxelData;

		if (Job.bDigsDirty && Job.DigWorldBox.IsValid && Job.Generator)
		{
			const FBox Box = Job.DigWorldBox.ExpandBy(DigExpandCm);
			const int32 X0 = FMath::Clamp(FMath::FloorToInt32((Box.Min.X - Ease.OriginCm.X) / TexelCm), 0, Size - 1);
			const int32 Y0 = FMath::Clamp(FMath::FloorToInt32((Box.Min.Y - Ease.OriginCm.Y) / TexelCm), 0, Size - 1);
			const int32 X1 = FMath::Clamp(FMath::FloorToInt32((Box.Max.X - Ease.OriginCm.X) / TexelCm), 0, Size - 1);
			const int32 Y1 = FMath::Clamp(FMath::FloorToInt32((Box.Max.Y - Ease.OriginCm.Y) / TexelCm), 0, Size - 1);

			float MinGen = 1.0e9f;
			float MaxGen = -1.0e9f;
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					MinGen = FMath::Min(MinGen, Ease.HeightM[Y * Size + X]);
					MaxGen = FMath::Max(MaxGen, Ease.HeightM[Y * Size + X]);
				}
			}

			const double DownM = FMath::Max(static_cast<double>(DigSearchDownM), MinGen - (Box.Min.Z - Job.RefCm.Z) * 0.01 + 8.0);
			const FVector A = WorldToVoxel(Job, FVector(Ease.OriginCm.X + X0 * TexelCm, Ease.OriginCm.Y + Y0 * TexelCm, Job.RefCm.Z + (MinGen - DownM) * 100.0));
			const FVector B = WorldToVoxel(Job, FVector(Ease.OriginCm.X + (X1 + 1) * TexelCm, Ease.OriginCm.Y + (Y1 + 1) * TexelCm, Job.RefCm.Z + (MaxGen + DigSearchUpM) * 100.0));
			const FVoxelIntBox Wanted(
				FIntVector(FMath::FloorToInt32(FMath::Min(A.X, B.X)) - 1, FMath::FloorToInt32(FMath::Min(A.Y, B.Y)) - 1, FMath::FloorToInt32(FMath::Min(A.Z, B.Z))),
				FIntVector(FMath::CeilToInt32(FMath::Max(A.X, B.X)) + 2, FMath::CeilToInt32(FMath::Max(A.Y, B.Y)) + 2, FMath::CeilToInt32(FMath::Max(A.Z, B.Z)) + 1));
			const FVoxelIntBox LockBounds = Wanted.Overlap(Data.WorldBounds);

			if (Wanted.Intersect(Data.WorldBounds) && LockBounds.IsValid())
			{
				FAstrosolMoonGeneratorInstance::FHeightArea Area;
				Job.Generator->GatherHeightArea(LockBounds.Min.X, LockBounds.Min.Y, LockBounds.Max.X, LockBounds.Max.Y, Area);
				const IAstrosolCaveOpenings* Openings = CaveOpeningsOf(Job.Generator.Get());
				FVoxelReadScopeLock Lock(Data, LockBounds, TEXT("AstrosolDustMap digs"));
				const int32 PerSide = FMath::Clamp(FMath::RoundToInt32(TexelCm / Job.VoxelSize), 1, 4);
				const double MPerVoxel = Job.VoxelSize * 0.01;

				for (int32 Y = Y0; Y <= Y1; ++Y)
				{
					if (Job.bCancel.load(std::memory_order_relaxed))
					{
						return;
					}
					for (int32 X = X0; X <= X1; ++X)
					{
						const FVector2D Center(Ease.OriginCm.X + (X + 0.5) * TexelCm, Ease.OriginCm.Y + (Y + 0.5) * TexelCm);
						float Deepest = 0.0f;
						float Highest = 0.0f;
						for (int32 SY = 0; SY < PerSide; ++SY)
						{
							for (int32 SX = 0; SX < PerSide; ++SX)
							{
								const FVector Voxel = WorldToVoxel(Job, FVector(
									Center.X + ((SX + 0.5) / PerSide - 0.5) * TexelCm,
									Center.Y + ((SY + 0.5) / PerSide - 0.5) * TexelCm,
									Job.RefCm.Z));
								const int32 VX = FMath::RoundToInt32(Voxel.X);
								const int32 VY = FMath::RoundToInt32(Voxel.Y);
								if (VX < LockBounds.Min.X || VY < LockBounds.Min.Y || VX >= LockBounds.Max.X || VY >= LockBounds.Max.Y)
								{
									continue;
								}
								// Near a cave opening, compare against the generated floor
								// so the opening is not treated as a dug hole.
								float Gen = Job.Generator->SampleHeightInArea(Area, VX, VY);
								if (Openings && Openings->IsNearOpening(VX, VY, 4.0f)
									&& !FindGeneratedTop(Data, LockBounds, VX, VY, Gen))
								{
									Gen = static_cast<float>(LockBounds.Min.Z);
								}
								float Top = Gen;
								if (!FindTopSolid(Data, LockBounds, VX, VY, LockBounds.Max.Z - 1, LockBounds.Min.Z, Top))
								{
									Top = static_cast<float>(LockBounds.Min.Z);
								}
								const float Change = static_cast<float>((Top - Gen) * MPerVoxel);
								Deepest = FMath::Min(Deepest, Change);
								Highest = FMath::Max(Highest, Change);
							}
						}
						const FIntPoint Key(FMath::RoundToInt32(Center.X), FMath::RoundToInt32(Center.Y));
						const float Change = -Deepest > Job.DigMatchM ? Deepest : Highest;
						if (FMath::Abs(Change) > Job.DigMatchM)
						{
							Job.DigOverridesM.Add(Key, Ease.HeightM[Y * Size + X] + Change);
						}
						else
						{
							Job.DigOverridesM.Remove(Key);
						}
					}
				}
			}
		}

		for (const TPair<FIntPoint, float>& Pair : Job.DigOverridesM)
		{
			const int32 X = FMath::RoundToInt32((Pair.Key.X - Ease.OriginCm.X) / TexelCm - 0.5);
			const int32 Y = FMath::RoundToInt32((Pair.Key.Y - Ease.OriginCm.Y) / TexelCm - 0.5);
			if (X >= 0 && Y >= 0 && X < Size && Y < Size)
			{
				Ease.HeightM[Y * Size + X] = Pair.Value;
			}
		}
	}

	void RasterCoverage(FAstrosolDustMapJob& Job, FAstrosolDustEase& Ease)
	{
		const int32 Size = Ease.Size;
		const int32 Count = Size * Size;
		Ease.Cover.Reset();
		Ease.Cover.SetNumZeroed(Count);

		FVector2D WorldMin;
		FVector2D WorldMax;
		WorldBoundsXYCm(Job, WorldMin, WorldMax);

		auto MarkWorldRect = [&](double MinX, double MinY, double MaxX, double MaxY)
		{
			const int32 X0 = FMath::Clamp(FMath::FloorToInt32((MinX - Ease.OriginCm.X) / Ease.TexelCm), 0, Size - 1);
			const int32 Y0 = FMath::Clamp(FMath::FloorToInt32((MinY - Ease.OriginCm.Y) / Ease.TexelCm), 0, Size - 1);
			const int32 X1 = FMath::Clamp(FMath::CeilToInt32((MaxX - Ease.OriginCm.X) / Ease.TexelCm) - 1, 0, Size - 1);
			const int32 Y1 = FMath::Clamp(FMath::CeilToInt32((MaxY - Ease.OriginCm.Y) / Ease.TexelCm) - 1, 0, Size - 1);
			if (X0 > X1 || Y0 > Y1)
			{
				return;
			}
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					const double Cx = Ease.OriginCm.X + (X + 0.5) * Ease.TexelCm;
					const double Cy = Ease.OriginCm.Y + (Y + 0.5) * Ease.TexelCm;
					if ((Cx >= MinX && Cx < MaxX && Cy >= MinY && Cy < MaxY) || (MaxX - MinX) < Ease.TexelCm)
					{
						Ease.Cover[Y * Size + X] = 1.0f;
					}
				}
			}
		};

		if (!Job.bCoverageAvailable)
		{
			MarkWorldRect(WorldMin.X, WorldMin.Y, WorldMax.X, WorldMax.Y);
		}
		else
		{
			for (const FIntRect& Rect : Job.CoveredRects)
			{
				const FVector A = VoxelToWorldCm(Job, FVector(Rect.Min.X, Rect.Min.Y, 0.0));
				const FVector B = VoxelToWorldCm(Job, FVector(Rect.Max.X, Rect.Max.Y, 0.0));
				MarkWorldRect(
					FMath::Min(A.X, B.X),
					FMath::Min(A.Y, B.Y),
					FMath::Max(A.X, B.X),
					FMath::Max(A.Y, B.Y));
			}

			// Uncovered cells that cannot reach the map edge are holes, such as one missing chunk.
			TArray<uint8> Outside;
			Outside.SetNumZeroed(Count);
			TArray<int32> Stack;
			Stack.Reserve(Size * 4);
			auto PushIfOpen = [&](int32 X, int32 Y)
			{
				if (X < 0 || Y < 0 || X >= Size || Y >= Size)
				{
					return;
				}
				const int32 Index = Y * Size + X;
				if (Ease.Cover[Index] > 0.0f || Outside[Index])
				{
					return;
				}
				Outside[Index] = 1;
				Stack.Add(Index);
			};
			for (int32 X = 0; X < Size; ++X)
			{
				PushIfOpen(X, 0);
				PushIfOpen(X, Size - 1);
			}
			for (int32 Y = 0; Y < Size; ++Y)
			{
				PushIfOpen(0, Y);
				PushIfOpen(Size - 1, Y);
			}
			while (Stack.Num() > 0)
			{
				const int32 Index = Stack.Pop(EAllowShrinking::No);
				const int32 X = Index % Size;
				const int32 Y = Index / Size;
				PushIfOpen(X - 1, Y);
				PushIfOpen(X + 1, Y);
				PushIfOpen(X, Y - 1);
				PushIfOpen(X, Y + 1);
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (Ease.Cover[Index] <= 0.0f && !Outside[Index])
				{
					Ease.Cover[Index] = 1.0f;
				}
			}
		}

		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const double Cx = Ease.OriginCm.X + (X + 0.5) * Ease.TexelCm;
				const double Cy = Ease.OriginCm.Y + (Y + 0.5) * Ease.TexelCm;
				if (Cx < WorldMin.X || Cy < WorldMin.Y || Cx >= WorldMax.X || Cy >= WorldMax.Y)
				{
					Ease.Cover[Y * Size + X] = 0.0f;
				}
			}
		}
	}

	float SampleHeight(const TArray<float>& HeightM, int32 Size, int32 X, int32 Y)
	{
		X = FMath::Clamp(X, 0, Size - 1);
		Y = FMath::Clamp(Y, 0, Size - 1);
		return HeightM[Y * Size + X];
	}

	void SweepExposure(
		const TArray<float>& HeightM,
		int32 Size,
		double TexelCm,
		const FVector& Toward,
		float BiasM,
		TArray<float>& OutLit)
	{
		OutLit.SetNumUninitialized(Size * Size);
		const FVector Light = Toward.GetSafeNormal();
		const float SinElev = FMath::Clamp(static_cast<float>(Light.Z), 0.0f, 1.0f);
		const float Horiz = static_cast<float>(FVector2D(Light.X, Light.Y).Size());
		if (Horiz < 0.001f)
		{
			for (int32 Index = 0; Index < Size * Size; ++Index)
			{
				OutLit[Index] = 1.0f;
			}
			return;
		}

		const bool bMajorX = FMath::Abs(Light.X) >= FMath::Abs(Light.Y);
		const float Major = static_cast<float>(bMajorX ? Light.X : Light.Y);
		const float Minor = static_cast<float>(bMajorX ? Light.Y : Light.X);
		const float Shift = Minor / FMath::Abs(Major);
		const float StepM = static_cast<float>(TexelCm * 0.01 * FMath::Sqrt(1.0f + Shift * Shift));
		const float Drop = StepM * SinElev / Horiz;

		auto IndexOf = [&](int32 Line, int32 Cell)
		{
			const int32 Along = Major > 0.0f ? Size - 1 - Line : Line;
			return bMajorX ? Cell * Size + Along : Along * Size + Cell;
		};

		TArray<float> Horizon;
		Horizon.SetNumUninitialized(Size * Size);
		auto SampleLine = [&](int32 Line, float Cell, float& Out)
		{
			if (Line < 0 || Cell < 0.0f || Cell > static_cast<float>(Size - 1))
			{
				return false;
			}
			const int32 C0 = FMath::Min(FMath::FloorToInt32(Cell), Size - 2);
			const float* Row = Horizon.GetData() + Line * Size + C0;
			Out = FMath::Lerp(Row[0], Row[1], Cell - C0);
			return true;
		};

		for (int32 Line = 0; Line < Size; ++Line)
		{
			for (int32 Cell = 0; Cell < Size; ++Cell)
			{
				const int32 Index = IndexOf(Line, Cell);
				const float Ground = HeightM[Index];
				float Incoming = Ground;
				float Upstream = 0.0f;
				const bool bHasUpstream = SampleLine(Line - 1, Cell + Shift, Upstream);
				if (bHasUpstream)
				{
					Incoming = Upstream - Drop;
				}
				Horizon[Line * Size + Cell] = FMath::Max(Ground, Incoming);
				OutLit[Index] = (!bHasUpstream || Ground + BiasM >= Incoming) ? 1.0f : 0.0f;
			}
		}
	}

	void MajorityLit(TArray<float>& Lit, int32 Size)
	{
		TArray<float> Src = Lit;
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const int32 Index = Y * Size + X;
				float Sum = Src[Index];
				Sum += Src[Y * Size + FMath::Clamp(X - 1, 0, Size - 1)];
				Sum += Src[Y * Size + FMath::Clamp(X + 1, 0, Size - 1)];
				Sum += Src[FMath::Clamp(Y - 1, 0, Size - 1) * Size + X];
				Sum += Src[FMath::Clamp(Y + 1, 0, Size - 1) * Size + X];
				Lit[Index] = Sum >= 3.0f ? 1.0f : 0.0f;
			}
		}
	}

	void ApplySlopeGain(
		const TArray<float>& HeightM,
		int32 Size,
		double TexelCm,
		const FVector& Toward,
		TArray<float>& Lit)
	{
		const FVector Light = Toward.GetSafeNormal();
		const float TexelM = static_cast<float>(TexelCm * 0.01);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float Hx0 = SampleHeight(HeightM, Size, X - 1, Y);
				const float Hx1 = SampleHeight(HeightM, Size, X + 1, Y);
				const float Hy0 = SampleHeight(HeightM, Size, X, Y - 1);
				const float Hy1 = SampleHeight(HeightM, Size, X, Y + 1);
				const float Dx = (Hx1 - Hx0) / FMath::Max(2.0f * TexelM, 0.01f);
				const float Dy = (Hy1 - Hy0) / FMath::Max(2.0f * TexelM, 0.01f);
				const FVector Normal = FVector(-Dx, -Dy, 1.0f).GetSafeNormal();
				const float Gain = FMath::SmoothStep(0.0f, 0.08f, static_cast<float>(FVector::DotProduct(Normal, Light)));
				Lit[Y * Size + X] *= Gain;
			}
		}
	}

	void BlurSeparable(TArray<float>& Values, int32 Size, double TexelCm, float BlurM)
	{
		const int32 Radius = FMath::Clamp(FMath::RoundToInt32(BlurM / FMath::Max(static_cast<float>(TexelCm * 0.01), 0.01f)), 0, 8);
		if (Radius <= 0)
		{
			return;
		}
		TArray<float> Temp;
		Temp.SetNumUninitialized(Size * Size);
		const float Weight = 1.0f / static_cast<float>(Radius * 2 + 1);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				float Sum = 0.0f;
				for (int32 K = -Radius; K <= Radius; ++K)
				{
					Sum += Values[Y * Size + FMath::Clamp(X + K, 0, Size - 1)];
				}
				Temp[Y * Size + X] = Sum * Weight;
			}
		}
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				float Sum = 0.0f;
				for (int32 K = -Radius; K <= Radius; ++K)
				{
					Sum += Temp[FMath::Clamp(Y + K, 0, Size - 1) * Size + X];
				}
				Values[Y * Size + X] = Sum * Weight;
			}
		}
	}

	void BuildLightTarget(
		FAstrosolDustEase& Ease,
		const FVector& Toward,
		float BiasM,
		float EdgeBlurM,
		TArray<float>& OutTarget)
	{
		TArray<float> Lit;
		SweepExposure(Ease.HeightM, Ease.Size, Ease.TexelCm, Toward, BiasM, Lit);
		MajorityLit(Lit, Ease.Size);
		ApplySlopeGain(Ease.HeightM, Ease.Size, Ease.TexelCm, Toward, Lit);
		BlurSeparable(Lit, Ease.Size, Ease.TexelCm, EdgeBlurM);
		OutTarget = MoveTemp(Lit);
	}

	void FadeChannel(TArray<float>& Current, const TArray<float>& Target, float FadeDt, float FadeSeconds)
	{
		const int32 Count = Current.Num();
		const float Step = FadeSeconds > KINDA_SMALL_NUMBER ? FMath::Clamp(FadeDt / FadeSeconds, 0.0f, 1.0f) : 1.0f;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Current[Index] < 0.0f)
			{
				Current[Index] = Target[Index];
				continue;
			}
			const float Delta = Target[Index] - Current[Index];
			if (FMath::Abs(Delta) <= Step)
			{
				Current[Index] = Target[Index];
			}
			else
			{
				Current[Index] += FMath::Sign(Delta) * Step;
			}
		}
	}

	bool ChannelSettled(const TArray<float>& Current, const TArray<float>& Target)
	{
		if (Current.Num() != Target.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Current.Num(); ++Index)
		{
			if (FMath::Abs(Current[Index] - Target[Index]) > 0.002f)
			{
				return false;
			}
		}
		return true;
	}

	void PackField(FAstrosolDustMapJob& Job, const FAstrosolDustEase& Ease, TSharedPtr<FAstrosolDustField, ESPMode::ThreadSafe>& OutField)
	{
		TSharedRef<FAstrosolDustField, ESPMode::ThreadSafe> Field = MakeShared<FAstrosolDustField, ESPMode::ThreadSafe>();
		Field->Size = Ease.Size;
		Field->TexelCm = Ease.TexelCm;
		Field->OriginCm = Ease.OriginCm;
		const int32 Count = Ease.Size * Ease.Size;
		Field->Texels.SetNumUninitialized(Count);
		Field->MinHeightM = UE_BIG_NUMBER;
		Field->MaxHeightM = -UE_BIG_NUMBER;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float Height = Ease.HeightM.IsValidIndex(Index) ? Ease.HeightM[Index] : 0.0f;
			const float Cover = Ease.Cover.IsValidIndex(Index) ? FMath::Clamp(Ease.Cover[Index], 0.0f, 1.0f) : 0.0f;
			const float Sun = Ease.Sun.IsValidIndex(Index) ? FMath::Clamp(Ease.Sun[Index], 0.0f, 1.0f) : 0.0f;
			const float Giant = Ease.Giant.IsValidIndex(Index) ? FMath::Clamp(Ease.Giant[Index], 0.0f, 1.0f) : 0.0f;
			Field->MinHeightM = FMath::Min(Field->MinHeightM, Height);
			Field->MaxHeightM = FMath::Max(Field->MaxHeightM, Height);
			Field->Texels[Index] = FFloat16Color(FLinearColor(Height, Sun * Cover, Giant * Cover, Cover));
		}
		if (Count <= 0)
		{
			Field->MinHeightM = 0.0f;
			Field->MaxHeightM = 0.0f;
			Job.bBadHeight = true;
		}
		OutField = Field;
	}

	void UpdateLight(FAstrosolDustEase& Ease, const FAstrosolDustMapJob& Job, bool bActive, bool bForce, const FVector& Toward,
		bool& bBuilt, FVector& Built, TArray<float>& Current, TArray<float>& Target, bool& bSettled)
	{
		if (!bActive)
		{
			// The global fade has finished, so the next rise starts from fresh exposure.
			bBuilt = false;
			for (int32 Index = 0; Index < Current.Num(); ++Index)
			{
				Current[Index] = FMath::Max(Current[Index], 0.0f);
				Target[Index] = Current[Index];
			}
			return;
		}
		const bool bFresh = !bBuilt;
		if (bFresh || bForce || FVector::DotProduct(Toward, Built) < Job.MinDirectionDot)
		{
			BuildLightTarget(Ease, Toward, Job.BiasM, Job.EdgeBlurM, Target);
			bBuilt = true;
			Built = Toward;
		}
		FadeChannel(Current, Target, Job.FadeDt, bFresh ? 0.0f : Job.FadeSeconds);
		bSettled = bSettled && ChannelSettled(Current, Target);
	}

	void UpdateLights(FAstrosolDustEase& Ease, const FAstrosolDustMapJob& Job, bool bForce, bool& bSettled)
	{
		bSettled = true;
		UpdateLight(Ease, Job, Job.bSunActive, bForce, Job.TowardSun, Ease.bSunBuilt, Ease.BuiltSun, Ease.Sun, Ease.TargetSun, bSettled);
		UpdateLight(Ease, Job, Job.bGiantActive, bForce, Job.TowardGiant, Ease.bGiantBuilt, Ease.BuiltGiant, Ease.Giant, Ease.TargetGiant, bSettled);
	}

	void RunMapJob(FAstrosolDustMapJob& Job)
	{
		if (Job.bCancel.load())
		{
			return;
		}
		if (Job.bNear && Job.NearHeights)
		{
			FillNearHeights(Job, Job.NearEase);
			ApplyDigs(Job, Job.NearEase);
			RasterCoverage(Job, Job.NearEase);
			BlurSeparable(Job.NearEase.Cover, Job.NearEase.Size, Job.NearEase.TexelCm, Job.EdgeBlurM);
			UpdateLights(Job.NearEase, Job, Job.bForceSweep, Job.bNearSettled);
			PackField(Job, Job.NearEase, Job.NearField);
		}

		if (Job.bCancel.load())
		{
			return;
		}
		if (Job.bFar && Job.FarHeightsM.Num() == Job.FarSize * Job.FarSize)
		{
			const bool bMoved = !SameGrid(Job.FarEase, Job.FarSize, Job.FarTexelCm, Job.FarOriginCm);
			ApplyFarHeights(Job, Job.FarEase);
			RasterCoverage(Job, Job.FarEase);
			UpdateLights(Job.FarEase, Job, bMoved, Job.bFarSettled);
			PackField(Job, Job.FarEase, Job.FarField);
		}
	}

	bool SampleField(
		const FAstrosolDustField& Field,
		const FVector& RefCm,
		const FVector& WorldCm,
		float& OutSun,
		float& OutGiant,
		double& OutGroundCm)
	{
		if (Field.Size < 2 || Field.Texels.Num() != Field.Size * Field.Size)
		{
			return false;
		}
		const float GridX = static_cast<float>((WorldCm.X - Field.OriginCm.X) / Field.TexelCm - 0.5);
		const float GridY = static_cast<float>((WorldCm.Y - Field.OriginCm.Y) / Field.TexelCm - 0.5);
		if (GridX < 0.0f || GridY < 0.0f || GridX > static_cast<float>(Field.Size - 1) || GridY > static_cast<float>(Field.Size - 1))
		{
			return false;
		}
		const int32 X0 = FMath::Clamp(FMath::FloorToInt32(GridX), 0, Field.Size - 2);
		const int32 Y0 = FMath::Clamp(FMath::FloorToInt32(GridY), 0, Field.Size - 2);
		const float Tx = FMath::Clamp(GridX - X0, 0.0f, 1.0f);
		const float Ty = FMath::Clamp(GridY - Y0, 0.0f, 1.0f);
		const FLinearColor C00 = Field.Texels[Y0 * Field.Size + X0].GetFloats();
		const FLinearColor C10 = Field.Texels[Y0 * Field.Size + X0 + 1].GetFloats();
		const FLinearColor C01 = Field.Texels[(Y0 + 1) * Field.Size + X0].GetFloats();
		const FLinearColor C11 = Field.Texels[(Y0 + 1) * Field.Size + X0 + 1].GetFloats();
		const FLinearColor Mix = FMath::Lerp(FMath::Lerp(C00, C10, Tx), FMath::Lerp(C01, C11, Tx), Ty);
		OutSun = Mix.G;
		OutGiant = Mix.B;
		OutGroundCm = RefCm.Z + static_cast<double>(Mix.R) * 100.0;
		return true;
	}

	void PlaceFarMap(FAstrosolDustMapState& State, AVoxelWorld& VoxelWorld, const FVector& CameraCm)
	{
		FAstrosolDustMapJob Scratch;
		Scratch.VoxelToWorld = VoxelWorld.GetTransform();
		Scratch.WorldOffset = FVector(VoxelWorld.GetWorldOffset());
		Scratch.VoxelSize = FMath::Max(static_cast<double>(VoxelWorld.VoxelSize), 1.0);
		Scratch.WorldBounds = VoxelWorld.GetWorldBounds();
		Scratch.RefCm = State.RefCm;

		FVector2D WorldMin;
		FVector2D WorldMax;
		WorldBoundsXYCm(Scratch, WorldMin, WorldMax);
		const double WorldW = FMath::Max(WorldMax.X - WorldMin.X, 1.0);
		const double WorldH = FMath::Max(WorldMax.Y - WorldMin.Y, 1.0);
		const double WorldExtent = FMath::Max(WorldW, WorldH);

		State.FarSize = FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("dust_far_map_size"), 256), 32, 1024);
		if (WorldExtent > FarCapCm)
		{
			State.bFarCapped = true;
			State.FarExtentCm = FarCapCm;
			const double Half = 0.5 * State.FarExtentCm;
			FVector2D Center(CameraCm.X, CameraCm.Y);
			Center.X = FMath::Clamp(Center.X, WorldMin.X + Half, WorldMax.X - Half);
			Center.Y = FMath::Clamp(Center.Y, WorldMin.Y + Half, WorldMax.Y - Half);
			if (WorldMax.X - WorldMin.X < State.FarExtentCm)
			{
				Center.X = 0.5 * (WorldMin.X + WorldMax.X);
			}
			if (WorldMax.Y - WorldMin.Y < State.FarExtentCm)
			{
				Center.Y = 0.5 * (WorldMin.Y + WorldMax.Y);
			}
			State.FarCenterCm = Center;
			State.FarOriginCm = Center - FVector2D(Half, Half);
		}
		else
		{
			State.bFarCapped = false;
			State.FarExtentCm = WorldExtent;
			State.FarOriginCm = WorldMin;
			State.FarCenterCm = 0.5 * (WorldMin + WorldMax);
		}
		State.FarTexelCm = State.FarExtentCm / static_cast<double>(State.FarSize);
	}
}

FAstrosolDustMap::FAstrosolDustMap() = default;

FAstrosolDustMap::~FAstrosolDustMap()
{
	Shutdown();
}

void FAstrosolDustMap::Init(UWorld* World, const FVector& RefCm)
{
	Shutdown();
	State = MakeUnique<FAstrosolDustMapState>();
	State->World = World;
	State->RefCm = RefCm;
	State->Coverage = MakeUnique<FAstrosolTerrainCoverage>();
	State->FarSize = FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("dust_far_map_size"), 256), 32, 1024);
	State->JobPeriod = 1.0f / FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_map_max_hz"), 4.0f), 0.25f);
	State->CoveragePeriod = 1.0f / AstrosolDustMap::CoverageHz;
	State->SecondsSinceJob = State->JobPeriod;
	State->SecondsSinceCoverage = State->CoveragePeriod;
	State->EdgeBlurM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_edge_blur_m"), 4.0f), 0.0f);
	State->BiasM = 0.15f;
	State->bFollowDigs = AstrosolGameConfig::GetInt(TEXT("dust_follow_digs"), 1) != 0;
	const float DirDeg = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_light_dir_deg"), 0.25f), 0.01f);
	State->MinDirectionDot = FMath::Cos(FMath::DegreesToRadians(static_cast<double>(DirDeg)));
}

void FAstrosolDustMap::Shutdown()
{
	if (!State)
	{
		return;
	}
	State->bShutdown = true;
	if (State->Job)
	{
		State->Job->bCancel = true;
		State->Job->Task.Wait();
		State->Job.Reset();
	}
	if (State->FarHeightJob)
	{
		State->FarHeightJob->bCancel = true;
		State->FarHeightJob->Task.Wait();
		State->FarHeightJob.Reset();
	}
	State.Reset();
}

void FAstrosolDustMap::NotifyTerrainEdited(const FVector& WorldCm)
{
	if (!State || State->bShutdown || !State->bFollowDigs)
	{
		return;
	}
	State->PendingDigs.Add(WorldCm);
	if (State->PendingDigBox.IsValid)
	{
		State->PendingDigBox += WorldCm;
	}
	else
	{
		State->PendingDigBox = FBox(WorldCm, WorldCm);
	}
	State->bDigsDirty = true;
}

bool FAstrosolDustMap::TakeFinished(TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe>& OutField, bool& bOutFar)
{
	if (!State)
	{
		return false;
	}
	if (State->PendingNear)
	{
		OutField = State->PendingNear;
		bOutFar = false;
		State->InstalledNear = State->PendingNear;
		State->PendingNear.Reset();
		return true;
	}
	if (State->PendingFar)
	{
		OutField = State->PendingFar;
		bOutFar = true;
		State->InstalledFar = State->PendingFar;
		State->PendingFar.Reset();
		return true;
	}
	return false;
}

bool FAstrosolDustMap::Sample(const FVector& WorldCm, float& OutSun, float& OutGiant, double& OutGroundCm) const
{
	OutSun = 0.0f;
	OutGiant = 0.0f;
	OutGroundCm = 0.0;
	if (!State)
	{
		return false;
	}
	if (State->InstalledNear && AstrosolDustMap::SampleField(*State->InstalledNear, State->RefCm, WorldCm, OutSun, OutGiant, OutGroundCm))
	{
		return true;
	}
	if (State->InstalledFar && AstrosolDustMap::SampleField(*State->InstalledFar, State->RefCm, WorldCm, OutSun, OutGiant, OutGroundCm))
	{
		return true;
	}
	return false;
}

void FAstrosolDustMap::Update(const FAstrosolDustMapInput& Input, float DeltaSeconds)
{
	using namespace AstrosolDustMap;

	if (!State || State->bShutdown || State->bDisabled)
	{
		return;
	}

	State->SecondsSinceJob += DeltaSeconds;
	State->SecondsSinceCoverage += DeltaSeconds;

	if (State->Job)
	{
		if (!State->Job->Task.IsCompleted())
		{
			return;
		}
		TSharedPtr<FAstrosolDustMapJob, ESPMode::ThreadSafe> Done = MoveTemp(State->Job);
		State->Job.Reset();
		Done->Task = UE::Tasks::FTask();
		if (Done->bBadHeight)
		{
			LogOnce(
				State->bLoggedHeights,
				TEXT("AstrosolDustMap heights"),
				TEXT("FAstrosolDustMap::Update"),
				TEXT("A dust height was not finite, so some dust cells may sit at the reference plane"));
		}
		State->NearEase = MoveTemp(Done->NearEase);
		State->FarEase = MoveTemp(Done->FarEase);
		State->DigOverridesM = MoveTemp(Done->DigOverridesM);
		if (Done->NearField)
		{
			State->PendingNear = Done->NearField;
			State->bNearSettled = Done->bNearSettled;
			State->bNearPublished = true;
		}
		if (Done->FarField)
		{
			State->PendingFar = Done->FarField;
			State->bFarSettled = Done->bFarSettled;
		}
	}

	if (State->FarHeightJob && State->FarHeightJob->Task.IsCompleted())
	{
		TSharedPtr<FAstrosolDustMapJob, ESPMode::ThreadSafe> Done = MoveTemp(State->FarHeightJob);
		State->FarHeightJob.Reset();
		Done->Task = UE::Tasks::FTask();
		if (Done->bCancel.load() || Done->FarHeightsM.Num() != Done->FarSize * Done->FarSize)
		{
			State->bFarHeightFailed = true;
			State->FarHeightRetrySeconds = 2.0f;
			LogOnce(
				State->bLoggedFarHeights,
				TEXT("AstrosolDustMap far heights"),
				TEXT("FAstrosolDustMap::Update"),
				TEXT("The far dust height map did not finish, so far dust stays off until a later retry"));
		}
		else
		{
			State->FarHeightsM = MoveTemp(Done->FarHeightsM);
			State->bFarHeightsReady = true;
			State->bFarHeightFailed = false;
			State->FarOriginCm = Done->FarOriginCm;
			State->FarTexelCm = Done->FarTexelCm;
			State->FarSize = Done->FarSize;
			if (Done->bBadHeight)
			{
				LogOnce(
					State->bLoggedHeights,
					TEXT("AstrosolDustMap heights"),
					TEXT("FAstrosolDustMap::Update"),
					TEXT("A far dust height was not finite, so some far dust cells may sit at the reference plane"));
			}
		}
	}

	UWorld* World = State->World.Get();
	if (!World)
	{
		return;
	}

	if (!State->VoxelWorld.IsValid())
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			State->VoxelWorld = *It;
			break;
		}
	}
	AVoxelWorld* VoxelWorld = State->VoxelWorld.Get();
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return;
	}

	if (!State->Generator)
	{
		const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = VoxelWorld->GetData().Generator;
		if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
		{
			State->bDisabled = true;
			LogOnce(
				State->bLoggedGenerator,
				TEXT("AstrosolDustMap generator"),
				TEXT("FAstrosolDustMap::Update"),
				TEXT("Voxel world does not use UAstrosolMoonGenerator, so dust maps stay off"));
			return;
		}
		State->Generator = StaticCastSharedRef<FAstrosolMoonGeneratorInstance>(Instance);
		PlaceFarMap(*State, *VoxelWorld, Input.CameraCm);
	}

	if (State->SecondsSinceCoverage >= State->CoveragePeriod && State->Coverage)
	{
		const bool bChanged = State->Coverage->Refresh(VoxelWorld);
		State->bCoverageAvailable = State->Coverage->IsAvailable();
		State->Coverage->GetCoveredRects(State->CoveredRects);
		State->SecondsSinceCoverage = 0.0f;
		if (bChanged)
		{
			State->bCoverageDirty = true;
		}
	}

	if (!Input.Heights || Input.Heights->Size < 2 || Input.Heights->Values.Num() != Input.Heights->Size * Input.Heights->Size)
	{
		return;
	}

	const bool bNeedFarPlace = State->bFarCapped
		&& FVector2D::DistSquared(FVector2D(Input.CameraCm.X, Input.CameraCm.Y), State->FarCenterCm) >= FMath::Square(FarRecenterCm);
	if (bNeedFarPlace && !State->FarHeightJob)
	{
		PlaceFarMap(*State, *VoxelWorld, Input.CameraCm);
		State->bFarHeightsReady = false;
		State->FarHeightsM.Reset();
	}

	const bool bNearHeightsChanged = State->LastHeights != Input.Heights;
	const bool bSunMoved = Input.bSunActive && (!State->NearEase.bSunBuilt
		|| FVector::DotProduct(Input.TowardSun, State->NearEase.BuiltSun) < State->MinDirectionDot);
	const bool bGiantMoved = Input.bGiantActive && (!State->NearEase.bGiantBuilt
		|| FVector::DotProduct(Input.TowardGiant, State->NearEase.BuiltGiant) < State->MinDirectionDot);
	const bool bFarSunMoved = Input.bSunActive && State->bFarHeightsReady && (!State->FarEase.bSunBuilt
		|| FVector::DotProduct(Input.TowardSun, State->FarEase.BuiltSun) < State->MinDirectionDot);
	const bool bFarGiantMoved = Input.bGiantActive && State->bFarHeightsReady && (!State->FarEase.bGiantBuilt
		|| FVector::DotProduct(Input.TowardGiant, State->FarEase.BuiltGiant) < State->MinDirectionDot);
	const bool bNeedNear = bNearHeightsChanged || bSunMoved || bGiantMoved || State->bCoverageDirty || State->bDigsDirty
		|| !State->bNearSettled || !State->NearEase.bHasMap
		|| (!Input.bSunActive && State->NearEase.bSunBuilt) || (!Input.bGiantActive && State->NearEase.bGiantBuilt);
	const bool bNeedFar = State->bFarHeightsReady && (bFarSunMoved || bFarGiantMoved || State->bCoverageDirty
		|| !State->bFarSettled || !State->FarEase.bHasMap || bNeedFarPlace
		|| (!Input.bSunActive && State->FarEase.bSunBuilt) || (!Input.bGiantActive && State->FarEase.bGiantBuilt));

	if (State->FarHeightRetrySeconds > 0.0f)
	{
		State->FarHeightRetrySeconds -= DeltaSeconds;
	}
	if (!State->bFarHeightsReady && !State->FarHeightJob && State->bNearPublished && State->Generator
		&& State->FarHeightRetrySeconds <= 0.0f)
	{
		TSharedRef<FAstrosolDustMapJob, ESPMode::ThreadSafe> FarJob = MakeShared<FAstrosolDustMapJob, ESPMode::ThreadSafe>();
		FarJob->bFarHeights = true;
		FarJob->Generator = State->Generator;
		FarJob->VoxelToWorld = VoxelWorld->GetTransform();
		FarJob->WorldOffset = FVector(VoxelWorld->GetWorldOffset());
		FarJob->VoxelSize = FMath::Max(static_cast<double>(VoxelWorld->VoxelSize), 1.0);
		FarJob->WorldBounds = VoxelWorld->GetWorldBounds();
		FarJob->RefCm = State->RefCm;
		FarJob->FarSize = State->FarSize;
		FarJob->FarTexelCm = State->FarTexelCm;
		FarJob->FarOriginCm = State->FarOriginCm;
		FarJob->Task = UE::Tasks::Launch(TEXT("AstrosolDustFarHeights"), [FarJob]()
		{
			AstrosolDustMap::BuildFarHeights(*FarJob);
		}, UE::Tasks::ETaskPriority::BackgroundLow);
		State->FarHeightJob = FarJob;
	}

	if (!bNeedNear && !bNeedFar)
	{
		State->LastHeights = Input.Heights;
		State->LastSun = Input.TowardSun;
		State->LastGiant = Input.TowardGiant;
		State->bLastSunActive = Input.bSunActive;
		State->bLastGiantActive = Input.bGiantActive;
		return;
	}

	if (State->Job || State->SecondsSinceJob < State->JobPeriod)
	{
		return;
	}

	TSharedRef<FAstrosolDustMapJob, ESPMode::ThreadSafe> NewJob = MakeShared<FAstrosolDustMapJob, ESPMode::ThreadSafe>();
	NewJob->bNear = bNeedNear;
	NewJob->bFar = bNeedFar;
	NewJob->FadeDt = FMath::Clamp(State->SecondsSinceJob, 0.0f, FMath::Max(State->JobPeriod * 2.0f, DeltaSeconds));
	NewJob->FadeSeconds = FMath::Max(Input.FadeSeconds, 0.01f);
	NewJob->RefCm = State->RefCm;
	NewJob->TowardSun = Input.TowardSun;
	NewJob->TowardGiant = Input.TowardGiant;
	NewJob->bSunActive = Input.bSunActive;
	NewJob->bGiantActive = Input.bGiantActive;
	NewJob->bForceSweep = bNearHeightsChanged || State->bDigsDirty;
	NewJob->MinDirectionDot = State->MinDirectionDot;
	NewJob->NearHeights = Input.Heights;
	NewJob->Generator = State->Generator;
	NewJob->VoxelData = VoxelWorld->GetDataSharedPtr();
	NewJob->VoxelToWorld = VoxelWorld->GetTransform();
	NewJob->WorldOffset = FVector(VoxelWorld->GetWorldOffset());
	NewJob->VoxelSize = FMath::Max(static_cast<double>(VoxelWorld->VoxelSize), 1.0);
	NewJob->WorldBounds = VoxelWorld->GetWorldBounds();
	NewJob->FarSize = State->FarSize;
	NewJob->FarTexelCm = State->FarTexelCm;
	NewJob->FarOriginCm = State->FarOriginCm;
	if (bNeedFar)
	{
		NewJob->FarHeightsM = State->FarHeightsM;
	}
	NewJob->bCoverageAvailable = State->bCoverageAvailable;
	NewJob->CoveredRects = State->CoveredRects;
	NewJob->bFollowDigs = State->bFollowDigs;
	NewJob->bDigsDirty = State->bDigsDirty;
	NewJob->DigWorldBox = State->PendingDigBox;
	NewJob->DigOverridesM = MoveTemp(State->DigOverridesM);
	NewJob->BiasM = State->BiasM;
	NewJob->EdgeBlurM = State->EdgeBlurM;
	NewJob->NearEase = MoveTemp(State->NearEase);
	NewJob->FarEase = MoveTemp(State->FarEase);
	NewJob->Task = UE::Tasks::Launch(TEXT("AstrosolDustMap"), [NewJob]()
	{
		AstrosolDustMap::RunMapJob(*NewJob);
	}, UE::Tasks::ETaskPriority::BackgroundNormal);

	State->Job = NewJob;
	State->SecondsSinceJob = 0.0f;
	State->LastHeights = Input.Heights;
	State->bCoverageDirty = false;
	if (State->bDigsDirty)
	{
		State->bDigsDirty = false;
		State->PendingDigs.Reset();
		State->PendingDigBox = FBox(ForceInit);
	}
}
