#include "AstrosolRockField.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolPickup.h"
#include "AstrosolRockCoverage.h"
#include "AstrosolRockScatter.h"
#include "AstrosolRockShapes.h"
#include "AstrosolTerrainCoverage.h"
#include "AstrosolWorldLayout.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "InstanceDataTypes.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "Tasks/Task.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "VoxelData/VoxelData.h"
#include "VoxelData/VoxelDataLock.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelIntBox.h"
#include "VoxelItemStack.h"
#include "VoxelValue.h"
#include "VoxelTools/VoxelDataTools.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"

#include <atomic>

enum class EAstrosolRockTier : uint8
{
	Near = 0,
	Mid = 1,
	Far = 2,
	None = 3
};

struct FAstrosolRockRecord
{
	int32 Id = INDEX_NONE;
	uint64 Key = 0;
	int32 Shape = 0;
	float Scale = 1.0f;
	FQuat Rotation = FQuat::Identity;
	FTransform TrueTransform = FTransform::Identity;
	FTransform Transform = FTransform::Identity;
	FVector VoxelLocation = FVector::ZeroVector;
	float GroundZ = 0.0f;
	FPrimitiveInstanceId InstanceId;
	int32 InstanceIndex = INDEX_NONE;
	FIntPoint Cell = FIntPoint::ZeroValue;
	uint8 Group = 0;
	uint8 Tier = static_cast<uint8>(EAstrosolRockTier::None);
	int32 Layer = INDEX_NONE;
	int32 SeatLOD = INDEX_NONE;
	int32 CachedLOD = INDEX_NONE;
	float SeatShiftCm = 0.0f;
	double HiddenSince = 0.0;
	bool bBoulder = false;
	bool bDropped = false;
	bool bLive = false;
	bool bUsed = false;
	bool bHasUncovered = false;
	bool bSeatPending = false;
	bool bFalling = false;
	bool bHasCoverageCache = false;
	bool bTerrainVisible = true;
	float Uncovered = 1.0f;
};

struct FAstrosolFallingRock
{
	int32 Shape = 0;
	float Scale = 1.0f;
	FQuat StartRotation = FQuat::Identity;
	FVector Location = FVector::ZeroVector;
	FVector StartLocation = FVector::ZeroVector;
	float LaunchUp = 0.0f;
	float Elapsed = 0.0f;
	float Duration = 0.1f;
	FVector SpinAxis = FVector::UpVector;
	float SpinDegPerSec = 0.0f;
	float SpinAngle = 0.0f;
	FTransform LandTransform = FTransform::Identity;
	// Unreal physics drives the fall. False only for the fallback arc where no terrain collision exists.
	bool bPhysics = false;
	float HoldSeconds = 0.0f;
	float CalmSeconds = 0.0f;
	float CheckSeconds = 0.0f;
	float RadiusCm = 10.0f;
	int32 Batch = 0;
	bool bCalm = false;
	bool bDamped = false;
	FVector Velocity = FVector::ZeroVector;
	FVector LastSafe = FVector::ZeroVector;
	uint64 Key = 0;
	int32 ExistingId = INDEX_NONE;
	bool bExisting = false;
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
};

struct FAstrosolRockCellNeed
{
	FIntPoint Cell = FIntPoint::ZeroValue;
	uint8 Group = 0;
	int32 Layer = INDEX_NONE;
	float DistSq = 0.0f;
};

struct FAstrosolRockCellJob
{
	TArray<FAstrosolRockCellNeed> Cells;
	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout;
	UE::Tasks::FTask Task;
	std::atomic<bool> bCancel{ false };
	std::atomic<bool> bDone{ false };
};

struct FAstrosolRockSeatItem
{
	int32 Id = INDEX_NONE;
	double X = 0.0;
	double Y = 0.0;
	int32 LOD = 0;
	float GroundZ = 0.0f;
	float CoarseZ = 0.0f;
};

struct FAstrosolRockSeatJob
{
	TArray<FAstrosolRockSeatItem> Items;
	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout;
	UE::Tasks::FTask Task;
	std::atomic<bool> bCancel{ false };
	std::atomic<bool> bDone{ false };
};

struct FAstrosolLoadedCell
{
	FIntPoint Cell = FIntPoint::ZeroValue;
	uint8 Group = 0;
	TArray<int32> RockIds;
	TArray<FAstrosolWorldFeature> Deferred;
};

struct FAstrosolRockFieldState
{
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout;
	TUniquePtr<FAstrosolTerrainCoverage> Coverage;
	TWeakObjectPtr<AActor> RockActor;
	TWeakObjectPtr<USceneComponent> Root;
	UStaticMesh* Meshes[AstrosolRockShapes::NumShapes] = {};
	UInstancedStaticMeshComponent* ShapeComps[AstrosolRockShapes::NumShapes][3] = {};
	TArray<int32> InstanceToId[AstrosolRockShapes::NumShapes][3];
	int32 CompShape[AstrosolRockShapes::NumShapes * 3] = {};
	int32 CompTier[AstrosolRockShapes::NumShapes * 3] = {};
	int32 CompCount = 0;

	FAstrosolRockSettings Settings;
	int32 LayerIndex[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	int32 CellSize[4] = { 32, 32, 32, 32 };
	TArray<FAstrosolRockRecord> Rocks;
	TArray<int32> FreeSlots;
	TMap<int32, int32> IdToIndex;
	TMap<uint64, int32> KeyToId;
	TSet<uint64> BrokenDropKeys;
	TMap<uint64, FTransform> MovedTransforms;
	TMap<uint64, FAstrosolLoadedCell> LoadedCells[4];
	TSet<uint64> InFlightCells[4];
	TArray<TSharedPtr<FAstrosolRockCellJob, ESPMode::ThreadSafe>> InFlight;
	TArray<TSharedPtr<FAstrosolRockSeatJob, ESPMode::ThreadSafe>> SeatInFlight;
	TArray<FAstrosolRockSeatItem> ReadySeats;
	TArray<FAstrosolFallingRock> Falling;

	TArray<int32> DroppedIds;
	TArray<TPair<FVector, double>> RecheckEdits;
	float GravityCm = 500.0f;
	float FallDampAfter = 4.0f;
	float FallGiveUpAfter = 10.0f;
	TStrongObjectPtr<UPhysicalMaterial> FallMaterial;
	int32 NextBatch = 1;
	bool bLoggedNoHull = false;
	FTimerHandle StreamTimer;
	FVector LastPawnLoc = FVector::ZeroVector;
	uint64 NextDropSerial = 1;
	int32 NextId = 1;
	bool bReady = false;
	bool bHaveFocus = false;
	bool bDisabled = false;
	bool bLoggedMesh = false;
	bool bLoggedGenerator = false;
	bool bLoggedLayout = false;
	bool bLoggedLayer = false;
	bool bLoggedSpawn = false;
	bool bCoverageWasAvailable = false;
	bool bNeedVisualScan = true;
};

namespace AstrosolRockField
{
	constexpr float StreamPeriod = 0.25f;
	constexpr float HysteresisM = 16.0f;
	constexpr float TierHysteresisM = 8.0f;
	constexpr int32 MaxInFlight = 8;
	constexpr int32 CellsPerTask = 16;
	constexpr int32 MaxAddsPerApply = 256;
	constexpr int32 MaxSeatItems = 256;
	constexpr float EditReachCm = 1200.0f;
	constexpr float SupportReachCm = 400.0f;
	constexpr double EditRecheckSeconds = 1.0;
	constexpr double CoverageGraceSeconds = 0.75;
	constexpr float LandSinkFraction = 0.08f;
	constexpr float SampleNudgeCm = 5.0f;
	// Ground inside a boulder cannot be dug, so a skin up to about one voxel thick stays on it.
	constexpr float DugReachCm = 120.0f;
	constexpr float DugStepCm = 30.0f;
	constexpr float SupportProbeCm = 18.0f;
	constexpr float FallHoldSeconds = 0.3f;
	constexpr float FallCalmSpeed = 12.0f;
	constexpr float FallCalmSpin = 30.0f;
	constexpr float FallCalmSeconds = 0.4f;
	constexpr float FallDampAfterBase = 4.0f;
	constexpr float FallGiveUpAfterBase = 10.0f;
	constexpr float EarthGravityMs2 = 9.8f;
	constexpr float DefaultGravityMs2 = 5.0f;
	constexpr float MinGravityMs2 = 0.5f;
	constexpr float FallCheckSeconds = 0.1f;
	constexpr float FallGroundSearchCm = 6000.0f;
	constexpr float LodSinkPerLodCm = 6.0f;
	constexpr float LodSinkCapFraction = 0.35f;
	constexpr float PawnMoveRescanCm = 200.0f;
	constexpr uint64 DropKeyBit = 1ull << 63;
	constexpr int32 NumTiers = 3;

	uint64 MakeCellKey(FIntPoint Cell)
	{
		return (static_cast<uint64>(static_cast<uint32>(Cell.X)) << 32)
			| static_cast<uint64>(static_cast<uint32>(Cell.Y));
	}

	TMap<uint64, FAstrosolLoadedCell>& LoadedGroup(FAstrosolRockFieldState& State, uint8 Group)
	{
		return State.LoadedCells[FMath::Clamp(static_cast<int32>(Group), 0, 3)];
	}

	int32 FloorDiv(int32 A, int32 B)
	{
		const int32 Used = FMath::Max(B, 1);
		const int32 Quot = A / Used;
		const int32 Rem = A % Used;
		return (Rem != 0 && ((Rem < 0) != (Used < 0))) ? Quot - 1 : Quot;
	}

	bool IsBoulderGroup(AstrosolRockShapes::EGroup Group)
	{
		return Group != AstrosolRockShapes::EGroup::Small;
	}

	int32 CompIndex(int32 Shape, int32 Tier)
	{
		return Shape * NumTiers + Tier;
	}

	float RangeCm(const FAstrosolRockSettings& Settings, uint8 Group)
	{
		const int32 Index = FMath::Clamp(static_cast<int32>(Group), 0, 3);
		return FMath::Max(Settings.RangeM[Index], 1.0f) * 100.0f;
	}

	float CollisionRangeCm(const FAstrosolRockSettings& Settings)
	{
		return FMath::Max(Settings.CollisionRangeM, 1.0f) * 100.0f;
	}

	float ShadowRangeCm(const FAstrosolRockSettings& Settings)
	{
		return FMath::Max(Settings.ShadowRangeM, Settings.CollisionRangeM) * 100.0f;
	}

	FVector VoxelToWorld(AVoxelWorld* VoxelWorld, const FVector& Voxel)
	{
		return VoxelWorld->LocalToGlobalFloat(FVoxelVector(Voxel));
	}

	FVector WorldToVoxel(AVoxelWorld* VoxelWorld, const FVector& World)
	{
		return VoxelWorld->GlobalToLocalFloat(World).ToFloat();
	}

	FTransform FeatureTransform(AVoxelWorld* VoxelWorld, const FAstrosolWorldFeature& Feature)
	{
		const FVector WorldLoc = VoxelToWorld(VoxelWorld, Feature.VoxelLocation);
		const FQuat WorldRot = VoxelWorld->GetActorQuat() * Feature.Rotation;
		return FTransform(WorldRot, WorldLoc, FVector(Feature.Scale));
	}

	float FootprintCm(int32 Shape, float Scale)
	{
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Shape];
		const float Dx = Info.Max.X - Info.Min.X;
		const float Dy = Info.Max.Y - Info.Min.Y;
		return 0.5f * FMath::Max(Dx, Dy) * Scale;
	}

	float RockHeightCm(int32 Shape, float Scale)
	{
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Shape];
		return FMath::Max(Info.Max.Z - Info.Min.Z, 1.0f) * Scale;
	}

	struct FDensityCache
	{
		AVoxelWorld* VoxelWorld = nullptr;
		TMap<FIntVector, float> Values;

		float Read(const FIntVector& Voxel)
		{
			if (const float* Found = Values.Find(Voxel))
			{
				return *Found;
			}
			float Value = 1.0f;
			if (VoxelWorld && VoxelWorld->IsCreated())
			{
				UVoxelDataTools::GetValue(Value, VoxelWorld, Voxel);
			}
			Values.Add(Voxel, Value);
			return Value;
		}

		float Trilinear(const FVector& VoxelPos)
		{
			const int32 X0 = FMath::FloorToInt32(VoxelPos.X);
			const int32 Y0 = FMath::FloorToInt32(VoxelPos.Y);
			const int32 Z0 = FMath::FloorToInt32(VoxelPos.Z);
			const float Tx = VoxelPos.X - static_cast<float>(X0);
			const float Ty = VoxelPos.Y - static_cast<float>(Y0);
			const float Tz = VoxelPos.Z - static_cast<float>(Z0);
			const float C000 = Read(FIntVector(X0, Y0, Z0));
			const float C100 = Read(FIntVector(X0 + 1, Y0, Z0));
			const float C010 = Read(FIntVector(X0, Y0 + 1, Z0));
			const float C110 = Read(FIntVector(X0 + 1, Y0 + 1, Z0));
			const float C001 = Read(FIntVector(X0, Y0, Z0 + 1));
			const float C101 = Read(FIntVector(X0 + 1, Y0, Z0 + 1));
			const float C011 = Read(FIntVector(X0, Y0 + 1, Z0 + 1));
			const float C111 = Read(FIntVector(X0 + 1, Y0 + 1, Z0 + 1));
			const float C00 = FMath::Lerp(C000, C100, Tx);
			const float C10 = FMath::Lerp(C010, C110, Tx);
			const float C01 = FMath::Lerp(C001, C101, Tx);
			const float C11 = FMath::Lerp(C011, C111, Tx);
			const float C0 = FMath::Lerp(C00, C10, Ty);
			const float C1 = FMath::Lerp(C01, C11, Ty);
			return FMath::Lerp(C0, C1, Tz);
		}

		float AtWorld(const FVector& World)
		{
			return Trilinear(WorldToVoxel(VoxelWorld, World));
		}
	};

	bool FindSurfaceBelow(FDensityCache& Cache, const FVector& Start, FVector& OutSurface, FVector& OutNormal)
	{
		const float VoxelSize = FMath::Max(Cache.VoxelWorld ? Cache.VoxelWorld->VoxelSize : 100.0f, 1.0f);
		const float Step = FMath::Max(VoxelSize * 0.25f, 10.0f);
		FVector Prev = Start + FVector(0.0f, 0.0f, Step);
		float PrevD = Cache.AtWorld(Prev);
		// A spot beside a boulder on a slope can start inside the ground. Climb out first.
		for (int32 Up = 0; Up < 24 && PrevD <= 0.0f; ++Up)
		{
			Prev.Z += Step;
			PrevD = Cache.AtWorld(Prev);
		}
		if (PrevD <= 0.0f)
		{
			return false;
		}
		const int32 MaxSteps = 400;
		for (int32 StepIndex = 0; StepIndex < MaxSteps; ++StepIndex)
		{
			const FVector Next = Prev - FVector(0.0f, 0.0f, Step);
			const float NextD = Cache.AtWorld(Next);
			if (PrevD > 0.0f && NextD <= 0.0f)
			{
				const float Denom = PrevD - NextD;
				const float Alpha = Denom > KINDA_SMALL_NUMBER ? PrevD / Denom : 1.0f;
				OutSurface = FMath::Lerp(Prev, Next, FMath::Clamp(Alpha, 0.0f, 1.0f));
				const float Probe = VoxelSize;
				const float Dx = Cache.AtWorld(OutSurface + FVector(Probe, 0.0f, 0.0f))
					- Cache.AtWorld(OutSurface - FVector(Probe, 0.0f, 0.0f));
				const float Dy = Cache.AtWorld(OutSurface + FVector(0.0f, Probe, 0.0f))
					- Cache.AtWorld(OutSurface - FVector(0.0f, Probe, 0.0f));
				const float Dz = Cache.AtWorld(OutSurface + FVector(0.0f, 0.0f, Probe))
					- Cache.AtWorld(OutSurface - FVector(0.0f, 0.0f, Probe));
				OutNormal = FVector(Dx, Dy, Dz).GetSafeNormal();
				if (OutNormal.IsNearlyZero() || OutNormal.Z < 0.15f)
				{
					OutNormal = FVector::UpVector;
				}
				return true;
			}
			Prev = Next;
			PrevD = NextD;
		}
		return false;
	}

	FTransform SettleOnGround(const FVector& Surface, const FVector& Normal, const FQuat& YawSource, int32 Shape, float Scale)
	{
		const FQuat Align = FQuat::FindBetweenNormals(FVector::UpVector, Normal.GetSafeNormal());
		const FQuat Yaw(FVector::UpVector, YawSource.Rotator().Yaw * (PI / 180.0f));
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Shape];
		const float Sink = (Info.Max.Z - Info.Min.Z) * Scale * LandSinkFraction;
		return FTransform(Align * Yaw, Surface - Normal.GetSafeNormal() * Sink, FVector(Scale));
	}

	/** Terrain density in one box, read under a single lock. Positions are in voxels. */
	struct FDensityBlock
	{
		FVoxelIntBox Bounds;
		FIntVector Size = FIntVector(1, 1, 1);
		TArray<float> Now;
		TArray<float> Before; // generated density, filled on demand
		const FVoxelGeneratorInstance* Generator = nullptr;

		int32 IndexOf(int32 X, int32 Y, int32 Z) const
		{
			X = FMath::Clamp(X - Bounds.Min.X, 0, Size.X - 1);
			Y = FMath::Clamp(Y - Bounds.Min.Y, 0, Size.Y - 1);
			Z = FMath::Clamp(Z - Bounds.Min.Z, 0, Size.Z - 1);
			return X + Size.X * (Y + Size.Y * Z);
		}

		bool Read(AVoxelWorld* VoxelWorld, const FBox& VoxelBox)
		{
			FVoxelData& Data = VoxelWorld->GetData();
			const FVoxelIntBox Wanted(
				FIntVector(FMath::FloorToInt32(VoxelBox.Min.X) - 1, FMath::FloorToInt32(VoxelBox.Min.Y) - 1, FMath::FloorToInt32(VoxelBox.Min.Z) - 1),
				FIntVector(FMath::CeilToInt32(VoxelBox.Max.X) + 2, FMath::CeilToInt32(VoxelBox.Max.Y) + 2, FMath::CeilToInt32(VoxelBox.Max.Z) + 2));
			if (!Wanted.Intersect(Data.WorldBounds))
			{
				return false;
			}
			Bounds = Wanted.Overlap(Data.WorldBounds);
			if (!Bounds.IsValid())
			{
				return false;
			}
			Size = Bounds.Size();
			Now.SetNumUninitialized(Size.X * Size.Y * Size.Z);
			Before.Init(TNumericLimits<float>::Max(), Now.Num());
			Generator = &Data.Generator.Get();
			FVoxelReadScopeLock Lock(Data, Bounds, TEXT("AstrosolRockField coverage"));
			int32 Index = 0;
			for (int32 Z = Bounds.Min.Z; Z < Bounds.Max.Z; ++Z)
			{
				for (int32 Y = Bounds.Min.Y; Y < Bounds.Max.Y; ++Y)
				{
					for (int32 X = Bounds.Min.X; X < Bounds.Max.X; ++X)
					{
						Now[Index++] = Data.GetValue(X, Y, Z, 0).ToFloat();
					}
				}
			}
			return true;
		}

		float Generated(int32 X, int32 Y, int32 Z)
		{
			const int32 Index = IndexOf(X, Y, Z);
			if (Before[Index] == TNumericLimits<float>::Max())
			{
				const int32 LX = Index % Size.X;
				const int32 LY = (Index / Size.X) % Size.Y;
				const int32 LZ = Index / (Size.X * Size.Y);
				Before[Index] = FMath::Clamp(static_cast<float>(Generator->GetValue(
					Bounds.Min.X + LX, Bounds.Min.Y + LY, Bounds.Min.Z + LZ, 0, FVoxelItemStack::Empty)), -1.0f, 1.0f);
			}
			return Before[Index];
		}

		template <typename TRead>
		static float Blend(const FVector& P, TRead&& At)
		{
			const int32 X = FMath::FloorToInt32(P.X);
			const int32 Y = FMath::FloorToInt32(P.Y);
			const int32 Z = FMath::FloorToInt32(P.Z);
			const float Tx = P.X - X;
			const float Ty = P.Y - Y;
			const float Tz = P.Z - Z;
			const float C0 = FMath::Lerp(
				FMath::Lerp(At(X, Y, Z), At(X + 1, Y, Z), Tx),
				FMath::Lerp(At(X, Y + 1, Z), At(X + 1, Y + 1, Z), Tx), Ty);
			const float C1 = FMath::Lerp(
				FMath::Lerp(At(X, Y, Z + 1), At(X + 1, Y, Z + 1), Tx),
				FMath::Lerp(At(X, Y + 1, Z + 1), At(X + 1, Y + 1, Z + 1), Tx), Ty);
			return FMath::Lerp(C0, C1, Tz);
		}

		float Density(const FVector& P) const
		{
			return Blend(P, [this](int32 X, int32 Y, int32 Z) { return Now[IndexOf(X, Y, Z)]; });
		}

		/** True where the player dug out ground that was generated solid. */
		bool IsDug(const FVector& P)
		{
			if (Density(P) <= 0.0f)
			{
				return false;
			}
			return Blend(P, [this](int32 X, int32 Y, int32 Z) { return Generated(X, Y, Z); }) <= 0.0f;
		}
	};

	/** Fraction of a boulder's surface that is in open air or beside dug-out ground. */
	float ComputeUncovered(AVoxelWorld* VoxelWorld, const FAstrosolRockRecord& Rock)
	{
		using namespace AstrosolRockCoverage;
		const int32 Row = Rock.Shape - FirstShape;
		if (!VoxelWorld || !VoxelWorld->IsCreated() || Row < 0 || Row >= NumBoulders)
		{
			return 1.0f;
		}
		FVector Starts[NumPoints];
		FVector Dirs[NumPoints];
		FBox VoxelBox(ForceInit);
		const float VoxelSize = FMath::Max(VoxelWorld->VoxelSize, 1.0f);
		for (int32 Index = 0; Index < NumPoints; ++Index)
		{
			const FPoint& Point = Points[Row][Index];
			const FVector World = Rock.TrueTransform.TransformPosition(FVector(Point.Position));
			const FVector Normal = Rock.TrueTransform.TransformVectorNoScale(FVector(Point.Normal)).GetSafeNormal();
			Starts[Index] = WorldToVoxel(VoxelWorld, World);
			Dirs[Index] = (WorldToVoxel(VoxelWorld, World + Normal * VoxelSize) - Starts[Index]).GetSafeNormal() / VoxelSize;
			VoxelBox += Starts[Index];
			VoxelBox += Starts[Index] + Dirs[Index] * DugReachCm;
		}
		FDensityBlock Block;
		if (!Block.Read(VoxelWorld, VoxelBox))
		{
			AstrosolLogFailure(
				TEXT("AstrosolRockField coverage"),
				TEXT("AstrosolRockField::ComputeUncovered"),
				FString::Printf(TEXT("Boulder %d lies outside the voxel world, so it counts as uncovered"), Rock.Id));
			return 1.0f;
		}

		int32 Open = 0;
		for (int32 Index = 0; Index < NumPoints; ++Index)
		{
			if (Block.Density(Starts[Index] + Dirs[Index] * SampleNudgeCm) > 0.0f)
			{
				++Open;
				continue;
			}
			for (float Reach = DugStepCm; Reach <= DugReachCm + 0.5f; Reach += DugStepCm)
			{
				if (Block.IsDug(Starts[Index] + Dirs[Index] * Reach))
				{
					++Open;
					break;
				}
			}
		}
		return static_cast<float>(Open) / static_cast<float>(NumPoints);
	}

	FVector RockCenter(int32 Shape, const FTransform& Transform)
	{
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Shape];
		return Transform.TransformPosition(0.5f * (FVector(Info.Min) + FVector(Info.Max)));
	}

	/** Radius of a sphere around the rock's center that holds most of it. */
	float RockRadiusCm(int32 Shape, float Scale)
	{
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Shape];
		return FMath::Max((Info.Max - Info.Min).Size() * 0.5f * Scale * 0.8f, 4.0f);
	}

	FCollisionResponseContainer GroundResponses()
	{
		FCollisionResponseContainer Responses(ECR_Ignore);
		Responses.SetResponse(ECC_WorldStatic, ECR_Block);
		Responses.SetResponse(ECC_WorldDynamic, ECR_Block);
		return Responses;
	}

	/** Nearest terrain or boulder collision along a line. */
	bool TraceGround(const FAstrosolRockFieldState& State, const FVector& Start, const FVector& End, FHitResult& OutHit, bool bTerrainOnly = false)
	{
		AActor* Owner = State.RockActor.Get();
		UWorld* World = Owner ? Owner->GetWorld() : nullptr;
		if (!World)
		{
			return false;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolRockGround), false);
		if (bTerrainOnly)
		{
			Params.AddIgnoredActor(Owner);
		}
		// Ask as a falling rock would, so only what stops a falling rock counts.
		return World->LineTraceSingleByChannel(OutHit, Start, End, ECC_PhysicsBody, Params, GroundResponses());
	}

	/** True when nothing holds a small rock up any more. */
	bool SupportIsAir(const FAstrosolRockFieldState& State, FDensityCache& Cache, const FAstrosolRockRecord& Rock)
	{
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Rock.Shape];
		const FVector Center = RockCenter(Rock.Shape, Rock.TrueTransform);
		const float Half = FBox(FVector(Info.Min), FVector(Info.Max)).TransformBy(Rock.TrueTransform).GetExtent().Z;
		const FVector Bottom = Center - FVector(0.0f, 0.0f, Half);
		if (Cache.AtWorld(Bottom) <= 0.0f || Cache.AtWorld(Bottom - FVector(0.0f, 0.0f, SupportProbeCm)) <= 0.0f)
		{
			return false;
		}
		// The density estimate can sit a little off the real surface in a dug hole.
		FHitResult Hit;
		return !TraceGround(State, Center, Bottom - FVector(0.0f, 0.0f, SupportProbeCm), Hit);
	}

	void ConfigureComp(UInstancedStaticMeshComponent* Comp, bool bBoulder, EAstrosolRockTier Tier, float EndCullCm)
	{
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCastShadow(Tier != EAstrosolRockTier::Far);
		Comp->SetCullDistances(FMath::Max(0, FMath::RoundToInt32(EndCullCm * 0.85f)), FMath::RoundToInt32(EndCullCm));
		Comp->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName, false);
		if (Tier != EAstrosolRockTier::Near)
		{
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			return;
		}
		if (bBoulder)
		{
			Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Comp->SetCollisionObjectType(ECC_WorldStatic);
			Comp->SetCollisionResponseToAllChannels(ECR_Block);
		}
		else
		{
			Comp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Comp->SetCollisionObjectType(ECC_WorldDynamic);
			Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
			Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		}
	}

	FAstrosolRockRecord* FindRecord(FAstrosolRockFieldState& State, int32 Id)
	{
		if (const int32* Index = State.IdToIndex.Find(Id))
		{
			if (State.Rocks.IsValidIndex(*Index) && State.Rocks[*Index].bUsed && State.Rocks[*Index].Id == Id)
			{
				return &State.Rocks[*Index];
			}
		}
		return nullptr;
	}

	bool BindVoxelWorld(FAstrosolRockFieldState& State, UWorld* World)
	{
		if (State.VoxelWorld.IsValid() && State.VoxelWorld->IsCreated() && State.Generator && State.Layout)
		{
			return true;
		}
		if (!State.VoxelWorld.IsValid())
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				State.VoxelWorld = *It;
				break;
			}
		}
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		if (!VoxelWorld || !VoxelWorld->IsCreated())
		{
			return false;
		}
		const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = VoxelWorld->GetData().Generator;
		if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
		{
			State.bDisabled = true;
			if (!State.bLoggedGenerator)
			{
				State.bLoggedGenerator = true;
				AstrosolLogFailure(
					TEXT("AstrosolRockField generator"),
					TEXT("AstrosolRockField::BindVoxelWorld"),
					TEXT("Voxel world does not use UAstrosolMoonGenerator, so surface rocks stay off"));
			}
			return false;
		}
		State.Generator = StaticCastSharedRef<FAstrosolMoonGeneratorInstance>(Instance);
		State.Layout = FAstrosolWorldLayout::Find(VoxelWorld);
		if (!State.Layout)
		{
			if (!State.bLoggedLayout)
			{
				State.bLoggedLayout = true;
				AstrosolLogFailure(
					TEXT("AstrosolRockField layout"),
					TEXT("AstrosolRockField::BindVoxelWorld"),
					TEXT("World layout is not ready yet, so surface rocks wait"));
			}
			return false;
		}
		State.bLoggedLayout = false;
		State.Settings = State.Layout->GetRockSettings();
		for (uint8 Group = 0; Group < 4; ++Group)
		{
			const FName Name = AstrosolRockScatter::LayerName(static_cast<AstrosolRockShapes::EGroup>(Group));
			State.LayerIndex[Group] = State.Layout->FindLayer(Name);
			if (State.LayerIndex[Group] == INDEX_NONE)
			{
				State.bDisabled = true;
				if (!State.bLoggedLayer)
				{
					State.bLoggedLayer = true;
					AstrosolLogFailure(
						TEXT("AstrosolRockField layer"),
						TEXT("AstrosolRockField::BindVoxelWorld"),
						FString::Printf(TEXT("World layout has no rock layer named %s"), *Name.ToString()));
				}
				return false;
			}
			if (const IAstrosolWorldFeatureLayer* Layer = State.Layout->GetLayer(State.LayerIndex[Group]))
			{
				State.CellSize[Group] = FMath::Max(Layer->GetCellSize(), 1);
			}
			else
			{
				State.CellSize[Group] = AstrosolRockScatter::CellSize;
			}
		}
		if (!State.Coverage)
		{
			State.Coverage = MakeUnique<FAstrosolTerrainCoverage>();
		}
		return true;
	}

	bool EnsureOwner(FAstrosolRockFieldState& State, UWorld* World)
	{
		if (State.RockActor.IsValid())
		{
			return true;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Actor)
		{
			if (!State.bLoggedSpawn)
			{
				State.bLoggedSpawn = true;
				AstrosolLogFailure(
					TEXT("AstrosolRockField owner"),
					TEXT("AstrosolRockField::EnsureOwner"),
					TEXT("Could not spawn the rock owner actor"));
			}
			return false;
		}
		Actor->SetActorTickEnabled(false);
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("RockRoot"));
		Root->SetMobility(EComponentMobility::Movable);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->AddInstanceComponent(Root);
		State.RockActor = Actor;
		State.Root = Root;
		return true;
	}

	bool LoadMeshes(FAstrosolRockFieldState& State)
	{
		bool bAny = false;
		for (int32 Shape = 0; Shape < AstrosolRockShapes::NumShapes; ++Shape)
		{
			if (State.Meshes[Shape])
			{
				bAny = true;
				continue;
			}
			const TCHAR* Name = AstrosolRockShapes::Shapes[Shape].MeshName;
			const FString Path = FString::Printf(
				TEXT("/Game/Astrosol/Terrain/SurfaceRocks/Meshes/%s.%s"), Name, Name);
			State.Meshes[Shape] = LoadObject<UStaticMesh>(nullptr, *Path);
			if (!State.Meshes[Shape])
			{
				if (!State.bLoggedMesh)
				{
					State.bLoggedMesh = true;
					AstrosolLogFailure(
						TEXT("AstrosolRockField mesh"),
						TEXT("AstrosolRockField::LoadMeshes"),
						FString::Printf(TEXT("Failed to load %s"), *Path));
				}
			}
			else
			{
				bAny = true;
			}
		}
		return bAny;
	}

	UInstancedStaticMeshComponent* EnsureShapeComp(FAstrosolRockFieldState& State, int32 Shape, int32 Tier)
	{
		if (Shape < 0 || Shape >= AstrosolRockShapes::NumShapes || Tier < 0 || Tier >= NumTiers)
		{
			return nullptr;
		}
		if (State.ShapeComps[Shape][Tier])
		{
			return State.ShapeComps[Shape][Tier];
		}
		AActor* Actor = State.RockActor.Get();
		USceneComponent* Root = State.Root.Get();
		UStaticMesh* Mesh = State.Meshes[Shape];
		if (!Actor || !Root || !Mesh)
		{
			return nullptr;
		}
		const bool bBoulder = IsBoulderGroup(AstrosolRockShapes::Shapes[Shape].Group);
		const float Cull = RangeCm(State.Settings, static_cast<uint8>(AstrosolRockShapes::Shapes[Shape].Group));
		UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(Actor);
		Comp->SetupAttachment(Root);
		Comp->SetStaticMesh(Mesh);
		ConfigureComp(Comp, bBoulder, static_cast<EAstrosolRockTier>(Tier), Cull);
		Comp->RegisterComponent();
		Actor->AddInstanceComponent(Comp);
		State.ShapeComps[Shape][Tier] = Comp;
		if (State.CompCount < AstrosolRockShapes::NumShapes * NumTiers)
		{
			State.CompShape[State.CompCount] = Shape;
			State.CompTier[State.CompCount] = Tier;
			++State.CompCount;
		}
		return Comp;
	}

	void RebuildInstanceMap(FAstrosolRockFieldState& State, int32 Shape, int32 Tier)
	{
		UInstancedStaticMeshComponent* Comp = State.ShapeComps[Shape][Tier];
		TArray<int32>& Map = State.InstanceToId[Shape][Tier];
		if (!Comp)
		{
			Map.Reset();
			return;
		}
		const int32 Count = Comp->GetInstanceCount();
		Map.Init(INDEX_NONE, Count);
		for (FAstrosolRockRecord& Rock : State.Rocks)
		{
			if (!Rock.bUsed || !Rock.bLive || Rock.Shape != Shape || Rock.Tier != Tier)
			{
				continue;
			}
			Rock.InstanceIndex = Comp->GetInstanceIndexForId(Rock.InstanceId);
			if (Map.IsValidIndex(Rock.InstanceIndex))
			{
				Map[Rock.InstanceIndex] = Rock.Id;
			}
		}
	}

	void ApplyDisplayTransform(FAstrosolRockFieldState& State, FAstrosolRockRecord& Rock)
	{
		const FVector Before = Rock.Transform.GetLocation();
		Rock.Transform = Rock.TrueTransform;
		if (Rock.bBoulder && Rock.SeatLOD > 0)
		{
			FVector Loc = Rock.Transform.GetLocation();
			Loc.Z += Rock.SeatShiftCm;
			Rock.Transform.SetLocation(Loc);
		}
		if (Rock.bLive && !Before.Equals(Rock.Transform.GetLocation(), 0.5))
		{
			if (UInstancedStaticMeshComponent* Comp = State.ShapeComps[Rock.Shape][Rock.Tier])
			{
				Comp->UpdateInstanceTransformById(Rock.InstanceId, Rock.Transform, true, true);
			}
		}
	}

	void RemoveLiveInstance(FAstrosolRockFieldState& State, FAstrosolRockRecord& Rock)
	{
		if (!Rock.bLive)
		{
			return;
		}
		const int32 Shape = Rock.Shape;
		const int32 Tier = Rock.Tier;
		bool bRebuild = false;
		if (UInstancedStaticMeshComponent* Comp = State.ShapeComps[Shape][Tier])
		{
			if (Rock.InstanceId.IsValid())
			{
				const int32 Index = Comp->GetInstanceIndexForId(Rock.InstanceId);
				Comp->RemoveInstanceById(Rock.InstanceId);
				// Only the near tier is ever hit, so only it keeps an index map.
				if (Tier == static_cast<int32>(EAstrosolRockTier::Near))
				{
					TArray<int32>& Map = State.InstanceToId[Shape][Tier];
					const int32 Count = Comp->GetInstanceCount();
					if (Map.Num() != Count + 1 || !Map.IsValidIndex(Index))
					{
						bRebuild = true;
					}
					else
					{
						if (Index < Count)
						{
							// Removal usually swaps the last instance into the freed slot.
							FAstrosolRockRecord* Moved = FindRecord(State, Map[Count]);
							if (Moved && Moved->bLive && Comp->GetInstanceIndexForId(Moved->InstanceId) == Index)
							{
								Map[Index] = Moved->Id;
								Moved->InstanceIndex = Index;
							}
							else
							{
								bRebuild = true;
							}
						}
						Map.SetNum(Count, EAllowShrinking::No);
					}
				}
			}
		}
		Rock.bLive = false;
		Rock.InstanceId = FPrimitiveInstanceId();
		Rock.InstanceIndex = INDEX_NONE;
		Rock.Tier = static_cast<uint8>(EAstrosolRockTier::None);
		if (bRebuild)
		{
			RebuildInstanceMap(State, Shape, Tier);
		}
	}

	int32 AllocRock(FAstrosolRockFieldState& State)
	{
		int32 Index = INDEX_NONE;
		if (State.FreeSlots.Num() > 0)
		{
			Index = State.FreeSlots.Pop(EAllowShrinking::No);
		}
		else
		{
			Index = State.Rocks.AddDefaulted();
		}
		FAstrosolRockRecord& Rock = State.Rocks[Index];
		Rock = FAstrosolRockRecord();
		Rock.Id = State.NextId++;
		Rock.bUsed = true;
		State.IdToIndex.Add(Rock.Id, Index);
		return Rock.Id;
	}

	void FreeRock(FAstrosolRockFieldState& State, int32 Id)
	{
		const int32* IndexPtr = State.IdToIndex.Find(Id);
		if (!IndexPtr || !State.Rocks.IsValidIndex(*IndexPtr))
		{
			return;
		}
		const int32 Index = *IndexPtr;
		FAstrosolRockRecord& Rock = State.Rocks[Index];
		if (Rock.bLive)
		{
			RemoveLiveInstance(State, Rock);
		}
		State.KeyToId.Remove(Rock.Key);
		State.IdToIndex.Remove(Id);
		Rock = FAstrosolRockRecord();
		State.FreeSlots.Add(Index);
	}

	bool BoulderHitsPawn(const FAstrosolRockRecord& Rock, const FVector& PawnLoc)
	{
		const float Radius = FootprintCm(Rock.Shape, Rock.Scale) + 90.0f;
		return FVector::DistSquared2D(Rock.TrueTransform.GetLocation(), PawnLoc) <= FMath::Square(Radius);
	}

	bool IsRockRemoved(FAstrosolRockFieldState& State, const FAstrosolRockRecord& Rock)
	{
		if (Rock.bDropped)
		{
			return State.BrokenDropKeys.Contains(Rock.Key);
		}
		return State.Layout && Rock.Layer != INDEX_NONE && State.Layout->IsRemoved(Rock.Layer, Rock.Key);
	}

	void CancelJobs(FAstrosolRockFieldState& State)
	{
		for (TSharedPtr<FAstrosolRockCellJob, ESPMode::ThreadSafe>& Job : State.InFlight)
		{
			if (Job)
			{
				Job->bCancel = true;
			}
		}
		for (TSharedPtr<FAstrosolRockSeatJob, ESPMode::ThreadSafe>& Job : State.SeatInFlight)
		{
			if (Job)
			{
				Job->bCancel = true;
			}
		}
		for (TSharedPtr<FAstrosolRockCellJob, ESPMode::ThreadSafe>& Job : State.InFlight)
		{
			if (Job)
			{
				Job->Task.Wait();
			}
		}
		for (TSharedPtr<FAstrosolRockSeatJob, ESPMode::ThreadSafe>& Job : State.SeatInFlight)
		{
			if (Job)
			{
				Job->Task.Wait();
			}
		}
		State.InFlight.Reset();
		State.SeatInFlight.Reset();
		State.ReadySeats.Reset();
		for (uint8 Group = 0; Group < 4; ++Group)
		{
			State.InFlightCells[Group].Reset();
		}
	}

	EAstrosolRockTier ChooseTier(const FAstrosolRockSettings& Settings, float DistCm, uint8 CurrentTier)
	{
		const float NearCm = CollisionRangeCm(Settings);
		const float ShadowCm = ShadowRangeCm(Settings);
		const float Hyst = TierHysteresisM * 100.0f;
		const EAstrosolRockTier Current = static_cast<EAstrosolRockTier>(CurrentTier);
		if (Current == EAstrosolRockTier::Near)
		{
			if (DistCm <= NearCm + Hyst)
			{
				return EAstrosolRockTier::Near;
			}
		}
		else if (DistCm <= NearCm)
		{
			return EAstrosolRockTier::Near;
		}
		if (Current == EAstrosolRockTier::Mid)
		{
			if (DistCm <= ShadowCm + Hyst)
			{
				return EAstrosolRockTier::Mid;
			}
		}
		else if (Current == EAstrosolRockTier::Far)
		{
			if (DistCm > ShadowCm - Hyst)
			{
				return EAstrosolRockTier::Far;
			}
			return EAstrosolRockTier::Mid;
		}
		if (DistCm <= ShadowCm)
		{
			return EAstrosolRockTier::Mid;
		}
		return EAstrosolRockTier::Far;
	}

	void QueryCoverage(FAstrosolRockFieldState& State, FAstrosolRockRecord& Rock, double Now, bool bCoverageChanged,
		bool& bOutShow, int32& OutLOD)
	{
		bOutShow = true;
		OutLOD = 0;
		if (!State.Coverage || !State.Coverage->IsAvailable())
		{
			Rock.HiddenSince = 0.0;
			Rock.bHasCoverageCache = false;
			Rock.bTerrainVisible = true;
			return;
		}
		if (!bCoverageChanged && Rock.bHasCoverageCache && Rock.HiddenSince <= 0.0)
		{
			bOutShow = Rock.bTerrainVisible;
			OutLOD = Rock.CachedLOD == INDEX_NONE ? 0 : Rock.CachedLOD;
			return;
		}
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		FVector Voxel = Rock.VoxelLocation;
		if (Rock.bDropped || State.MovedTransforms.Contains(Rock.Key))
		{
			if (VoxelWorld)
			{
				Voxel = WorldToVoxel(VoxelWorld, Rock.TrueTransform.GetLocation());
			}
		}
		const double Z = Rock.bDropped ? Voxel.Z : static_cast<double>(Rock.GroundZ);
		OutLOD = State.Coverage->GetLOD(Voxel.X, Voxel.Y, Z);
		Rock.CachedLOD = OutLOD;
		Rock.bHasCoverageCache = true;
		if (OutLOD != INDEX_NONE)
		{
			Rock.HiddenSince = 0.0;
			Rock.bTerrainVisible = true;
			return;
		}
		if (Rock.bLive)
		{
			if (Rock.HiddenSince <= 0.0)
			{
				Rock.HiddenSince = Now;
			}
			if (Now - Rock.HiddenSince < CoverageGraceSeconds)
			{
				OutLOD = Rock.SeatLOD == INDEX_NONE ? 0 : Rock.SeatLOD;
				Rock.bTerrainVisible = true;
				State.bNeedVisualScan = true;
				return;
			}
		}
		Rock.bTerrainVisible = false;
		bOutShow = false;
	}

	float ComputeSeatShiftCm(AVoxelWorld* VoxelWorld, const FAstrosolRockRecord& Rock, int32 LOD, float CoarseZ)
	{
		if (LOD <= 0)
		{
			return 0.0f;
		}
		const float VoxelSize = FMath::Max(VoxelWorld ? VoxelWorld->VoxelSize : 100.0f, 1.0f);
		float ShiftCm = FMath::Min(0.0f, CoarseZ - Rock.GroundZ) * VoxelSize;
		ShiftCm -= LodSinkPerLodCm * static_cast<float>(LOD);
		const float Cap = RockHeightCm(Rock.Shape, Rock.Scale) * LodSinkCapFraction;
		return FMath::Max(ShiftCm, -Cap);
	}

	void QueueSeat(FAstrosolRockFieldState& State, FAstrosolRockRecord& Rock, int32 LOD)
	{
		if (!Rock.bBoulder || Rock.bDropped)
		{
			return;
		}
		if (LOD <= 0 && Rock.SeatLOD <= 0)
		{
			return;
		}
		if (LOD <= 0)
		{
			Rock.SeatLOD = 0;
			Rock.SeatShiftCm = 0.0f;
			Rock.bSeatPending = false;
			ApplyDisplayTransform(State, Rock);
			return;
		}
		if (Rock.SeatLOD == LOD && !Rock.bSeatPending)
		{
			return;
		}
		Rock.bSeatPending = true;
		Rock.SeatLOD = LOD;
	}

	void LaunchSeatJob(FAstrosolRockFieldState& State)
	{
		if (!State.Layout || State.SeatInFlight.Num() > 0)
		{
			return;
		}
		TArray<FAstrosolRockSeatItem> Items;
		for (FAstrosolRockRecord& Rock : State.Rocks)
		{
			if (!Rock.bUsed || !Rock.bSeatPending || !Rock.bBoulder)
			{
				continue;
			}
			FAstrosolRockSeatItem Item;
			Item.Id = Rock.Id;
			Item.X = Rock.VoxelLocation.X;
			Item.Y = Rock.VoxelLocation.Y;
			Item.LOD = FMath::Max(Rock.SeatLOD, 1);
			Item.GroundZ = Rock.GroundZ;
			if (AVoxelWorld* VoxelWorld = State.VoxelWorld.Get())
			{
				if (State.MovedTransforms.Contains(Rock.Key))
				{
					const FVector Voxel = WorldToVoxel(VoxelWorld, Rock.TrueTransform.GetLocation());
					Item.X = Voxel.X;
					Item.Y = Voxel.Y;
					Item.GroundZ = Voxel.Z;
				}
			}
			Items.Add(Item);
			if (Items.Num() >= MaxSeatItems)
			{
				break;
			}
		}
		if (Items.Num() == 0)
		{
			return;
		}
		TSharedRef<FAstrosolRockSeatJob, ESPMode::ThreadSafe> Job = MakeShared<FAstrosolRockSeatJob, ESPMode::ThreadSafe>();
		Job->Items = MoveTemp(Items);
		Job->Layout = State.Layout;
		Job->Task = UE::Tasks::Launch(TEXT("AstrosolRockFieldSeat"), [Job]()
		{
			if (!Job->bCancel.load(std::memory_order_relaxed) && Job->Layout)
			{
				for (FAstrosolRockSeatItem& Item : Job->Items)
				{
					if (Job->bCancel.load(std::memory_order_relaxed))
					{
						break;
					}
					Item.CoarseZ = Job->Layout->GetHeightAtLOD(Item.X, Item.Y, Item.LOD);
				}
			}
			Job->bDone.store(true, std::memory_order_release);
		}, UE::Tasks::ETaskPriority::BackgroundNormal);
		State.SeatInFlight.Add(Job);
	}

	void CollectReadySeats(FAstrosolRockFieldState& State)
	{
		for (int32 Index = State.SeatInFlight.Num() - 1; Index >= 0; --Index)
		{
			TSharedPtr<FAstrosolRockSeatJob, ESPMode::ThreadSafe> Job = State.SeatInFlight[Index];
			if (!Job || !Job->bDone.load(std::memory_order_acquire))
			{
				continue;
			}
			Job->Task.Wait();
			State.SeatInFlight.RemoveAtSwap(Index);
			if (!Job->bCancel.load(std::memory_order_relaxed))
			{
				State.ReadySeats.Append(Job->Items);
			}
		}
	}

	void ApplyReadySeats(FAstrosolRockFieldState& State)
	{
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		for (const FAstrosolRockSeatItem& Item : State.ReadySeats)
		{
			FAstrosolRockRecord* Rock = FindRecord(State, Item.Id);
			if (!Rock || !Rock->bSeatPending || Rock->SeatLOD != Item.LOD)
			{
				continue;
			}
			Rock->SeatShiftCm = ComputeSeatShiftCm(VoxelWorld, *Rock, Item.LOD, Item.CoarseZ);
			Rock->SeatLOD = Item.LOD;
			Rock->bSeatPending = false;
			ApplyDisplayTransform(State, *Rock);
		}
		State.ReadySeats.Reset();
	}

	void CollectReady(FAstrosolRockFieldState& State)
	{
		for (int32 Index = State.InFlight.Num() - 1; Index >= 0; --Index)
		{
			TSharedPtr<FAstrosolRockCellJob, ESPMode::ThreadSafe> Job = State.InFlight[Index];
			if (!Job || !Job->bDone.load(std::memory_order_acquire))
			{
				continue;
			}
			Job->Task.Wait();
			State.InFlight.RemoveAtSwap(Index);
			for (const FAstrosolRockCellNeed& Need : Job->Cells)
			{
				State.InFlightCells[FMath::Clamp(static_cast<int32>(Need.Group), 0, 3)].Remove(MakeCellKey(Need.Cell));
			}
		}
	}

	void UnloadCell(FAstrosolRockFieldState& State, uint8 Group, uint64 CellKey)
	{
		FAstrosolLoadedCell* Loaded = LoadedGroup(State, Group).Find(CellKey);
		if (!Loaded)
		{
			return;
		}
		TArray<int32> Ids = Loaded->RockIds;
		LoadedGroup(State, Group).Remove(CellKey);
		for (int32 Id : Ids)
		{
			if (FAstrosolRockRecord* Rock = FindRecord(State, Id))
			{
				if (Rock->bDropped)
				{
					continue;
				}
				FreeRock(State, Id);
			}
		}
	}

	bool TryPlace(FAstrosolRockFieldState& State, const FAstrosolWorldFeature& Feature, FIntPoint Cell, uint8 Group,
		const FVector& PawnLoc, TArray<int32>& OutIds, TArray<FAstrosolWorldFeature>& Deferred)
	{
		const int32 Layer = State.LayerIndex[FMath::Clamp(static_cast<int32>(Group), 0, 3)];
		if (State.Layout && Layer != INDEX_NONE && State.Layout->IsRemoved(Layer, Feature.Key))
		{
			return true;
		}
		if (Feature.Variant < 0 || Feature.Variant >= AstrosolRockShapes::NumShapes)
		{
			return true;
		}
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		if (!VoxelWorld)
		{
			return false;
		}

		if (const int32* ExistingId = State.KeyToId.Find(Feature.Key))
		{
			if (FAstrosolRockRecord* Existing = FindRecord(State, *ExistingId))
			{
				OutIds.Add(Existing->Id);
			}
			return true;
		}

		const int32 Id = AllocRock(State);
		FAstrosolRockRecord* RockPtr = FindRecord(State, Id);
		if (!RockPtr)
		{
			return false;
		}
		FAstrosolRockRecord& Rock = *RockPtr;
		Rock.Key = Feature.Key;
		Rock.Shape = Feature.Variant;
		Rock.Scale = Feature.Scale;
		Rock.Rotation = Feature.Rotation;
		Rock.VoxelLocation = Feature.VoxelLocation;
		Rock.GroundZ = Feature.GroundZ;
		Rock.Cell = Cell;
		Rock.Group = Group;
		Rock.Layer = Layer;
		Rock.bBoulder = IsBoulderGroup(AstrosolRockShapes::Shapes[Feature.Variant].Group);
		Rock.Uncovered = Rock.bBoulder ? 0.0f : 1.0f;
		Rock.bHasUncovered = !Rock.bBoulder;
		if (const FTransform* Moved = State.MovedTransforms.Find(Feature.Key))
		{
			Rock.TrueTransform = *Moved;
		}
		else
		{
			Rock.TrueTransform = FeatureTransform(VoxelWorld, Feature);
		}
		Rock.Transform = Rock.TrueTransform;

		if (Rock.bBoulder && BoulderHitsPawn(Rock, PawnLoc))
		{
			FreeRock(State, Id);
			Deferred.Add(Feature);
			return true;
		}

		State.KeyToId.Add(Rock.Key, Rock.Id);
		OutIds.Add(Id);
		return true;
	}

	void ApplyCell(FAstrosolRockFieldState& State, uint8 Group, FIntPoint Cell, const FAstrosolWorldFeatureCell& Contents, const FVector& PawnLoc)
	{
		const uint64 CellKey = MakeCellKey(Cell);
		if (LoadedGroup(State, Group).Contains(CellKey))
		{
			return;
		}
		FAstrosolLoadedCell Loaded;
		Loaded.Cell = Cell;
		Loaded.Group = Group;
		for (const FAstrosolWorldFeature& Feature : Contents.Features)
		{
			TryPlace(State, Feature, Cell, Group, PawnLoc, Loaded.RockIds, Loaded.Deferred);
		}
		if (Loaded.RockIds.Num() > 0)
		{
			State.bNeedVisualScan = true;
		}
		LoadedGroup(State, Group).Add(CellKey, MoveTemp(Loaded));
	}

	void RetryDeferred(FAstrosolRockFieldState& State, const FVector& PawnLoc)
	{
		for (uint8 Group = 0; Group < 4; ++Group)
		{
			for (TPair<uint64, FAstrosolLoadedCell>& Pair : LoadedGroup(State, Group))
			{
				FAstrosolLoadedCell& Loaded = Pair.Value;
				for (int32 Index = Loaded.Deferred.Num() - 1; Index >= 0; --Index)
				{
					TArray<FAstrosolWorldFeature> Still;
					if (TryPlace(State, Loaded.Deferred[Index], Loaded.Cell, Loaded.Group, PawnLoc, Loaded.RockIds, Still))
					{
						if (Still.Num() == 0)
						{
							Loaded.Deferred.RemoveAt(Index);
							State.bNeedVisualScan = true;
						}
					}
				}
			}
		}
	}

	void SyncRockVisual(FAstrosolRockFieldState& State, FAstrosolRockRecord& Rock, const FVector& PawnLoc, double Now,
		bool bCoverageChanged, TArray<TPair<int32, int32>>& PendingAdds, TArray<TPair<float, int32>>& NewShows)
	{
		if (Rock.bFalling)
		{
			return;
		}
		const float DistCm = FVector::Dist2D(Rock.TrueTransform.GetLocation(), PawnLoc);
		const float Range = RangeCm(State.Settings, Rock.Group) + (Rock.bLive ? HysteresisM * 100.0f : 0.0f);
		bool bShow = DistCm <= Range;
		int32 LOD = 0;
		if (bShow)
		{
			QueryCoverage(State, Rock, Now, bCoverageChanged, bShow, LOD);
		}
		else
		{
			Rock.bHasCoverageCache = false;
			Rock.HiddenSince = 0.0;
		}
		if (!bShow)
		{
			if (Rock.bLive)
			{
				RemoveLiveInstance(State, Rock);
			}
			Rock.HiddenSince = 0.0;
			return;
		}

		QueueSeat(State, Rock, LOD);
		const EAstrosolRockTier Wanted = ChooseTier(State.Settings, DistCm, Rock.bLive ? Rock.Tier : static_cast<uint8>(EAstrosolRockTier::None));
		if (Rock.bLive && Rock.Tier == static_cast<uint8>(Wanted))
		{
			return;
		}
		if (!Rock.bLive && Rock.bBoulder && Wanted == EAstrosolRockTier::Near && BoulderHitsPawn(Rock, PawnLoc))
		{
			return;
		}
		if (Rock.bLive)
		{
			// Tier swaps happen in the same pass, so the rock never blinks out.
			RemoveLiveInstance(State, Rock);
			PendingAdds.Add(TPair<int32, int32>(Rock.Id, static_cast<int32>(Wanted)));
			return;
		}
		NewShows.Add(TPair<float, int32>(DistCm, Rock.Id));
	}

	void FlushAdds(FAstrosolRockFieldState& State, TArray<TPair<int32, int32>>& PendingAdds)
	{
		TArray<int32> IdsByComp[AstrosolRockShapes::NumShapes][NumTiers];
		TArray<FTransform> XfByComp[AstrosolRockShapes::NumShapes][NumTiers];
		for (const TPair<int32, int32>& Item : PendingAdds)
		{
			FAstrosolRockRecord* Rock = FindRecord(State, Item.Key);
			if (!Rock || Rock->bLive)
			{
				continue;
			}
			const int32 Shape = Rock->Shape;
			const int32 Tier = Item.Value;
			if (!EnsureShapeComp(State, Shape, Tier))
			{
				continue;
			}
			ApplyDisplayTransform(State, *Rock);
			IdsByComp[Shape][Tier].Add(Rock->Id);
			XfByComp[Shape][Tier].Add(Rock->Transform);
		}
		for (int32 Shape = 0; Shape < AstrosolRockShapes::NumShapes; ++Shape)
		{
			for (int32 Tier = 0; Tier < NumTiers; ++Tier)
			{
				if (IdsByComp[Shape][Tier].Num() == 0)
				{
					continue;
				}
				UInstancedStaticMeshComponent* Comp = State.ShapeComps[Shape][Tier];
				if (!Comp)
				{
					continue;
				}
				Comp->PreAllocateInstancesMemory(IdsByComp[Shape][Tier].Num());
				const TArray<FPrimitiveInstanceId> NewIds = Comp->AddInstancesById(XfByComp[Shape][Tier], true, false);
				TArray<int32>& Map = State.InstanceToId[Shape][Tier];
				for (int32 Index = 0; Index < IdsByComp[Shape][Tier].Num(); ++Index)
				{
					FAstrosolRockRecord* Rock = FindRecord(State, IdsByComp[Shape][Tier][Index]);
					if (!Rock || !NewIds.IsValidIndex(Index) || !NewIds[Index].IsValid())
					{
						continue;
					}
					Rock->InstanceId = NewIds[Index];
					Rock->bLive = true;
					Rock->Tier = static_cast<uint8>(Tier);
					if (Tier != static_cast<int32>(EAstrosolRockTier::Near))
					{
						continue;
					}
					Rock->InstanceIndex = Comp->GetInstanceIndexForId(Rock->InstanceId);
					if (Rock->InstanceIndex >= Map.Num())
					{
						Map.SetNum(Rock->InstanceIndex + 1);
					}
					if (Map.IsValidIndex(Rock->InstanceIndex))
					{
						Map[Rock->InstanceIndex] = Rock->Id;
					}
				}
			}
		}
		PendingAdds.Reset();
	}

	void RefreshVisuals(FAstrosolRockFieldState& State, const FVector& PawnLoc, double Now, bool bCoverageChanged)
	{
		State.bNeedVisualScan = false;
		TArray<TPair<int32, int32>> PendingAdds;
		TArray<TPair<float, int32>> NewShows;
		for (FAstrosolRockRecord& Rock : State.Rocks)
		{
			if (Rock.bUsed)
			{
				SyncRockVisual(State, Rock, PawnLoc, Now, bCoverageChanged, PendingAdds, NewShows);
			}
		}
		if (NewShows.Num() > MaxAddsPerApply)
		{
			NewShows.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
			NewShows.SetNum(MaxAddsPerApply, EAllowShrinking::No);
			State.bNeedVisualScan = true;
		}
		for (const TPair<float, int32>& Show : NewShows)
		{
			const EAstrosolRockTier Wanted = ChooseTier(State.Settings, Show.Key, static_cast<uint8>(EAstrosolRockTier::None));
			PendingAdds.Add(TPair<int32, int32>(Show.Value, static_cast<int32>(Wanted)));
		}
		if (PendingAdds.Num() > 0)
		{
			FlushAdds(State, PendingAdds);
		}
	}

	/** Shows a rock in the same frame its fall ends. */
	void ShowLanded(FAstrosolRockFieldState& State, FAstrosolRockRecord& Rock)
	{
		Rock.bFalling = false;
		Rock.bHasCoverageCache = false;
		Rock.HiddenSince = 0.0;
		TArray<TPair<int32, int32>> Adds;
		Adds.Add(TPair<int32, int32>(Rock.Id, static_cast<int32>(EAstrosolRockTier::Near)));
		FlushAdds(State, Adds);
	}

	void LaunchNeeded(FAstrosolRockFieldState& State, const FVector& PawnVoxel, const FVector& PawnLoc)
	{
		TArray<FAstrosolRockCellNeed> Needed;
		TArray<FAstrosolRockCellNeed> ReadyNow;
		for (uint8 Group = 0; Group < 4; ++Group)
		{
			const int32 CellSize = State.CellSize[Group];
			const float RangeVox = FMath::Max(State.Settings.RangeM[Group], 1.0f);
			const int32 Radius = FMath::CeilToInt32(RangeVox / static_cast<float>(CellSize)) + 1;
			const int32 CenterX = FloorDiv(FMath::FloorToInt32(PawnVoxel.X), CellSize);
			const int32 CenterY = FloorDiv(FMath::FloorToInt32(PawnVoxel.Y), CellSize);
			const int32 Layer = State.LayerIndex[Group];
			for (int32 Y = CenterY - Radius; Y <= CenterY + Radius; ++Y)
			{
				for (int32 X = CenterX - Radius; X <= CenterX + Radius; ++X)
				{
					const FIntPoint Cell(X, Y);
					const uint64 Key = MakeCellKey(Cell);
					if (LoadedGroup(State, Group).Contains(Key) || State.InFlightCells[Group].Contains(Key))
					{
						continue;
					}
					const float CellCenterX = (static_cast<float>(X) + 0.5f) * CellSize;
					const float CellCenterY = (static_cast<float>(Y) + 0.5f) * CellSize;
					const float DistSq = FMath::Square(CellCenterX - PawnVoxel.X) + FMath::Square(CellCenterY - PawnVoxel.Y);
					if (DistSq > FMath::Square(RangeVox + CellSize))
					{
						continue;
					}
					FAstrosolRockCellNeed Need{ Cell, Group, Layer, DistSq };
					if (State.Layout && State.Layout->FindCell(Layer, Cell))
					{
						ReadyNow.Add(Need);
					}
					else
					{
						Needed.Add(Need);
					}
				}
			}
		}

		ReadyNow.Sort([](const FAstrosolRockCellNeed& A, const FAstrosolRockCellNeed& B) { return A.DistSq < B.DistSq; });
		for (const FAstrosolRockCellNeed& Need : ReadyNow)
		{
			if (!State.Layout)
			{
				break;
			}
			if (FAstrosolWorldFeatureCellPtr Found = State.Layout->FindCell(Need.Layer, Need.Cell))
			{
				ApplyCell(State, Need.Group, Need.Cell, *Found, PawnLoc);
			}
		}

		Needed.Sort([](const FAstrosolRockCellNeed& A, const FAstrosolRockCellNeed& B) { return A.DistSq < B.DistSq; });
		int32 Cursor = 0;
		while (Cursor < Needed.Num() && State.InFlight.Num() < MaxInFlight)
		{
			TSharedRef<FAstrosolRockCellJob, ESPMode::ThreadSafe> Job = MakeShared<FAstrosolRockCellJob, ESPMode::ThreadSafe>();
			Job->Layout = State.Layout;
			const int32 Take = FMath::Min(CellsPerTask, Needed.Num() - Cursor);
			for (int32 Index = 0; Index < Take; ++Index)
			{
				const FAstrosolRockCellNeed& Need = Needed[Cursor + Index];
				Job->Cells.Add(Need);
				State.InFlightCells[Need.Group].Add(MakeCellKey(Need.Cell));
			}
			Cursor += Take;
			Job->Task = UE::Tasks::Launch(TEXT("AstrosolRockField"), [Job]()
			{
				if (!Job->bCancel.load(std::memory_order_relaxed) && Job->Layout)
				{
					for (const FAstrosolRockCellNeed& Need : Job->Cells)
					{
						if (Job->bCancel.load(std::memory_order_relaxed))
						{
							break;
						}
						Job->Layout->GetCell(Need.Layer, Need.Cell);
					}
				}
				Job->bDone.store(true, std::memory_order_release);
			}, UE::Tasks::ETaskPriority::BackgroundNormal);
			State.InFlight.Add(Job);
		}

		TArray<TPair<uint8, uint64>> ToUnload;
		for (uint8 Group = 0; Group < 4; ++Group)
		{
			const int32 CellSize = State.CellSize[Group];
			for (const TPair<uint64, FAstrosolLoadedCell>& Pair : LoadedGroup(State, Group))
			{
				const FAstrosolLoadedCell& Loaded = Pair.Value;
				const float UnloadVox = FMath::Max(State.Settings.RangeM[Loaded.Group], 1.0f) + HysteresisM;
				const float CellCenterX = (static_cast<float>(Loaded.Cell.X) + 0.5f) * CellSize;
				const float CellCenterY = (static_cast<float>(Loaded.Cell.Y) + 0.5f) * CellSize;
				const float DistSq = FMath::Square(CellCenterX - PawnVoxel.X) + FMath::Square(CellCenterY - PawnVoxel.Y);
				if (DistSq > FMath::Square(UnloadVox + CellSize))
				{
					ToUnload.Add(TPair<uint8, uint64>(Group, Pair.Key));
				}
			}
		}
		for (const TPair<uint8, uint64>& Item : ToUnload)
		{
			UnloadCell(State, Item.Key, Item.Value);
		}

		RetryDeferred(State, PawnLoc);
	}

	int32 PickSmallShape(bool bBreccia, FRandomStream& Rng)
	{
		TArray<int32, TInlineAllocator<16>> Choices;
		for (int32 Shape = 0; Shape < AstrosolRockShapes::NumShapes; ++Shape)
		{
			if (AstrosolRockShapes::Shapes[Shape].Group == AstrosolRockShapes::EGroup::Small
				&& AstrosolRockShapes::Shapes[Shape].bBreccia == bBreccia)
			{
				Choices.Add(Shape);
			}
		}
		if (Choices.Num() == 0)
		{
			return 0;
		}
		return Choices[Rng.RandRange(0, Choices.Num() - 1)];
	}

	UPhysicalMaterial* FallMaterial(FAstrosolRockFieldState& State)
	{
		if (!State.FallMaterial)
		{
			UPhysicalMaterial* Material = NewObject<UPhysicalMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
			Material->Friction = 0.9f;
			Material->StaticFriction = 1.0f;
			Material->bOverrideFrictionCombineMode = true;
			Material->FrictionCombineMode = EFrictionCombineMode::Max;
			Material->Restitution = 0.15f;
			Material->bOverrideRestitutionCombineMode = true;
			Material->RestitutionCombineMode = EFrictionCombineMode::Min;
			State.FallMaterial.Reset(Material);
		}
		return State.FallMaterial.Get();
	}

	UStaticMeshComponent* MakeFallingMesh(FAstrosolRockFieldState& State, const FAstrosolFallingRock& Fall, const FTransform& Transform, bool bPhysics)
	{
		AActor* Actor = State.RockActor.Get();
		USceneComponent* Root = State.Root.Get();
		UStaticMesh* Mesh = State.Meshes[Fall.Shape];
		if (!Actor || !Root || !Mesh)
		{
			return nullptr;
		}
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Actor);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetGenerateOverlapEvents(false);
		if (bPhysics)
		{
			// Falling rocks hit terrain, boulders, and each other. The player and the aim ray pass through.
			Comp->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName, false);
			Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Comp->SetCollisionObjectType(ECC_PhysicsBody);
			FCollisionResponseContainer Responses = GroundResponses();
			Responses.SetResponse(ECC_PhysicsBody, ECR_Block);
			Comp->SetCollisionResponseToChannels(Responses);
			Comp->BodyInstance.bUseCCD = true;
			Comp->BodyInstance.SetMaxDepenetrationVelocity(150.0f);
			Comp->BodyInstance.SleepFamily = ESleepFamily::Custom;
			Comp->BodyInstance.CustomSleepThresholdMultiplier = 3.0f;
			Comp->SetPhysMaterialOverride(FallMaterial(State));
			Comp->SetLinearDamping(0.05f);
			Comp->SetAngularDamping(1.0f);
		}
		else
		{
			Comp->SetupAttachment(Root);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Comp->SetWorldTransform(Transform);
		Comp->RegisterComponent();
		Actor->AddInstanceComponent(Comp);
		return Comp;
	}

	void StartFallingVisual(FAstrosolRockFieldState& State, FAstrosolFallingRock& Fall)
	{
		Fall.Mesh = MakeFallingMesh(State, Fall, FTransform(Fall.StartRotation, Fall.Location, FVector(Fall.Scale)), false);
	}

	void FinishFalling(FAstrosolRockFieldState& State, FAstrosolFallingRock& Fall)
	{
		if (UStaticMeshComponent* Comp = Fall.Mesh.Get())
		{
			Comp->DestroyComponent();
		}
		Fall.Mesh.Reset();

		if (Fall.bExisting)
		{
			if (FAstrosolRockRecord* Rock = FindRecord(State, Fall.ExistingId))
			{
				Rock->TrueTransform = Fall.LandTransform;
				Rock->Transform = Fall.LandTransform;
				State.MovedTransforms.Add(Rock->Key, Rock->TrueTransform);
				if (AVoxelWorld* VoxelWorld = State.VoxelWorld.Get())
				{
					Rock->VoxelLocation = WorldToVoxel(VoxelWorld, Rock->TrueTransform.GetLocation());
					Rock->GroundZ = Rock->VoxelLocation.Z;
				}
				Rock->SeatLOD = 0;
				Rock->SeatShiftCm = 0.0f;
				Rock->bSeatPending = false;
				ShowLanded(State, *Rock);
			}
			return;
		}

		const int32 Id = AllocRock(State);
		FAstrosolRockRecord* RockPtr = FindRecord(State, Id);
		if (!RockPtr)
		{
			return;
		}
		FAstrosolRockRecord& Rock = *RockPtr;
		Rock.Key = Fall.Key;
		Rock.Shape = Fall.Shape;
		Rock.Scale = Fall.Scale;
		Rock.Rotation = Fall.LandTransform.GetRotation();
		Rock.TrueTransform = Fall.LandTransform;
		Rock.Transform = Fall.LandTransform;
		Rock.bBoulder = false;
		Rock.bDropped = true;
		Rock.bHasUncovered = true;
		Rock.Uncovered = 1.0f;
		Rock.Group = 0;
		Rock.Layer = INDEX_NONE;
		if (AVoxelWorld* VoxelWorld = State.VoxelWorld.Get())
		{
			Rock.VoxelLocation = WorldToVoxel(VoxelWorld, Rock.TrueTransform.GetLocation());
			Rock.GroundZ = Rock.VoxelLocation.Z;
		}
		State.DroppedIds.Add(Id);
		State.KeyToId.Add(Rock.Key, Id);
		ShowLanded(State, Rock);
	}

	/** Aims a falling rock so its arc ends exactly on its landing spot. */
	void PlanFall(const FAstrosolRockFieldState& State, FAstrosolFallingRock& Fall, float LaunchUp)
	{
		Fall.StartLocation = Fall.Location;
		Fall.LaunchUp = LaunchUp;
		const float Drop = FMath::Max(static_cast<float>(Fall.Location.Z - Fall.LandTransform.GetLocation().Z), 0.0f);
		const float G = State.GravityCm;
		Fall.Duration = FMath::Max((LaunchUp + FMath::Sqrt(LaunchUp * LaunchUp + 2.0f * G * Drop)) / G, 0.05f);
	}

	void ReleasePhysics(FAstrosolFallingRock& Fall, UStaticMeshComponent* Comp)
	{
		Comp->SetSimulatePhysics(true);
		Comp->SetPhysicsMaxAngularVelocityInDegrees(720.0f);
		Comp->SetPhysicsLinearVelocity(Fall.Velocity);
		Comp->SetPhysicsAngularVelocityInDegrees(Fall.SpinAxis * Fall.SpinDegPerSec);
	}

	/** Hands a rock to Unreal physics. False when it cannot be simulated there. */
	bool StartPhysicsFall(FAstrosolRockFieldState& State, FAstrosolFallingRock& Fall, const FTransform& Transform)
	{
		UStaticMesh* Mesh = State.Meshes[Fall.Shape];
		UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
		if (!Body || Body->AggGeom.GetElementCount() == 0)
		{
			if (!State.bLoggedNoHull)
			{
				State.bLoggedNoHull = true;
				AstrosolLogFailure(
					TEXT("AstrosolRockField fall physics"),
					TEXT("AstrosolRockField::StartPhysicsFall"),
					FString::Printf(TEXT("%s has no simple collision, so it falls along a fixed arc"), AstrosolRockShapes::Shapes[Fall.Shape].MeshName));
			}
			return false;
		}
		UStaticMeshComponent* Comp = MakeFallingMesh(State, Fall, Transform, true);
		if (!Comp)
		{
			return false;
		}
		Fall.Mesh = Comp;
		Fall.bPhysics = true;
		Fall.RadiusCm = RockRadiusCm(Fall.Shape, Fall.Scale);
		Fall.Location = Transform.GetLocation();
		Fall.StartLocation = Fall.Location;
		Fall.LastSafe = RockCenter(Fall.Shape, Transform);
		Fall.Elapsed = 0.0f;
		if (Fall.HoldSeconds <= 0.0f)
		{
			ReleasePhysics(Fall, Comp);
			if (!Comp->IsSimulatingPhysics())
			{
				AstrosolLogFailure(
					TEXT("AstrosolRockField fall physics"),
					TEXT("AstrosolRockField::StartPhysicsFall"),
					FString::Printf(TEXT("Physics would not start for %s, so it falls along a fixed arc"), AstrosolRockShapes::Shapes[Fall.Shape].MeshName));
				Comp->DestroyComponent();
				Fall.Mesh.Reset();
				Fall.bPhysics = false;
				return false;
			}
		}
		State.Falling.Add(Fall);
		return true;
	}

	/** Resting pose under a point, from the real surface when it has collision. */
	bool FindRest(const FAstrosolRockFieldState& State, FDensityCache& Cache, const FVector& From, const FQuat& Yaw, int32 Shape, float Scale, FTransform& Out)
	{
		FHitResult Hit;
		if (TraceGround(State, From, From - FVector(0.0f, 0.0f, FallGroundSearchCm), Hit) && !Hit.bStartPenetrating)
		{
			const FVector Normal = Hit.ImpactNormal.Z < 0.15f ? FVector::UpVector : FVector(Hit.ImpactNormal);
			Out = SettleOnGround(Hit.ImpactPoint, Normal, Yaw, Shape, Scale);
			return true;
		}
		FVector Surface;
		FVector Normal;
		if (!FindSurfaceBelow(Cache, From, Surface, Normal))
		{
			return false;
		}
		Out = SettleOnGround(Surface, Normal, Yaw, Shape, Scale);
		return true;
	}

	/** True when a sphere of this size at Center touches no terrain or boulder. */
	bool IsClear(const FAstrosolRockFieldState& State, FDensityCache& Cache, const FVector& Center, float Radius)
	{
		AActor* Owner = State.RockActor.Get();
		UWorld* World = Owner ? Owner->GetWorld() : nullptr;
		if (!World || Cache.AtWorld(Center) <= 0.0f)
		{
			return false;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolRockClear), false);
		return !World->OverlapAnyTestByChannel(Center, FQuat::Identity, ECC_PhysicsBody, FCollisionShape::MakeSphere(Radius), Params, GroundResponses());
	}

	void SpawnBoulderDrops(FAstrosolRockFieldState& State, const FAstrosolRockRecord& Boulder)
	{
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		if (!VoxelWorld || !VoxelWorld->IsCreated())
		{
			return;
		}
		const int32 Count = AstrosolRockScatter::DropCount(State.Settings, Boulder.Shape, Boulder.Scale);
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Boulder.Shape];
		const FVector TopWorld = Boulder.TrueTransform.TransformPosition(FVector(Info.Top));
		const FVector CenterWorld = RockCenter(Boulder.Shape, Boulder.TrueTransform);
		const float Foot = FootprintCm(Boulder.Shape, Boulder.Scale);
		const float Height = (Info.Max.Z - Info.Min.Z) * Boulder.Scale;
		const float Spread = FMath::Max(Foot * 0.7f, 30.0f * FMath::Sqrt(static_cast<float>(FMath::Max(Count, 1))));
		FRandomStream Rng(static_cast<int32>(Boulder.Key) ^ static_cast<int32>(Boulder.Key >> 32) ^ 0x51ed);
		TArray<FSphere> Taken;
		FDensityCache Cache;
		Cache.VoxelWorld = VoxelWorld;
		const int32 Batch = State.NextBatch++;

		for (int32 Drop = 0; Drop < Count; ++Drop)
		{
			const int32 Shape = PickSmallShape(Info.bBreccia, Rng);
			const float Variation = FMath::Clamp(State.Settings.SizeVariation, 0.0f, 0.9f);
			const float Scale = Rng.FRandRange(1.0f - Variation, 1.0f + Variation);
			const float Radius = RockRadiusCm(Shape, Scale);

			FAstrosolFallingRock Fall;
			Fall.Shape = Shape;
			Fall.Scale = Scale;
			Fall.Batch = Batch;
			Fall.Key = DropKeyBit | State.NextDropSerial++;
			Fall.StartRotation = FRotator(Rng.FRandRange(-20.0f, 20.0f), Rng.FRandRange(0.0f, 360.0f), Rng.FRandRange(-20.0f, 20.0f)).Quaternion();
			Fall.SpinAxis = FVector(Rng.FRandRange(-1.0f, 1.0f), Rng.FRandRange(-1.0f, 1.0f), Rng.FRandRange(-1.0f, 1.0f)).GetSafeNormal();
			if (Fall.SpinAxis.IsNearlyZero())
			{
				Fall.SpinAxis = FVector::UpVector;
			}
			Fall.SpinDegPerSec = Rng.FRandRange(90.0f, 280.0f);

			// Start inside the upper part of the boulder, in open air and apart from the other drops.
			FVector Center = TopWorld + FVector(0.0f, 0.0f, Radius);
			bool bFound = false;
			for (int32 Attempt = 0; Attempt < 24 && !bFound; ++Attempt)
			{
				const float Angle = Rng.FRandRange(0.0f, 2.0f * PI);
				const float Out = Spread * FMath::Sqrt(Rng.FRand());
				const FVector Try(CenterWorld.X + FMath::Cos(Angle) * Out, CenterWorld.Y + FMath::Sin(Angle) * Out,
					TopWorld.Z - Height * Rng.FRandRange(0.05f, 0.4f) + Radius + Attempt * Radius * 0.1f);
				bool bFree = true;
				for (const FSphere& Other : Taken)
				{
					if (FVector::DistSquared(Try, Other.Center) < FMath::Square(Radius + Other.W))
					{
						bFree = false;
						break;
					}
				}
				if (bFree && IsClear(State, Cache, Try, Radius))
				{
					Center = Try;
					bFound = true;
				}
			}
			if (!bFound)
			{
				// Stack the rest above the boulder's top.
				for (int32 Lift = 0; Lift < 40 && !bFound; ++Lift)
				{
					const FVector Try = TopWorld + FVector(0.0f, 0.0f, Radius * (1.0f + Lift));
					bool bFree = true;
					for (const FSphere& Other : Taken)
					{
						bFree &= FVector::DistSquared(Try, Other.Center) >= FMath::Square(Radius + Other.W);
					}
					if (bFree && IsClear(State, Cache, Try, Radius))
					{
						Center = Try;
						bFound = true;
					}
				}
			}
			Taken.Add(FSphere(Center, Radius));

			FTransform Start(Fall.StartRotation, FVector::ZeroVector, FVector(Scale));
			Start.SetLocation(Center - RockCenter(Shape, Start));
			Fall.Location = Start.GetLocation();

			if (!FindRest(State, Cache, Center, Fall.StartRotation, Shape, Scale, Fall.LandTransform))
			{
				AstrosolLogFailure(
					TEXT("AstrosolRockField drop"),
					TEXT("AstrosolRockField::SpawnBoulderDrops"),
					TEXT("No ground found under a dropped rock, so it rests at the boulder's base"));
				Fall.LandTransform = SettleOnGround(FVector(Center.X, Center.Y, Boulder.TrueTransform.GetLocation().Z),
					FVector::UpVector, Fall.StartRotation, Shape, Scale);
			}

			const float LaunchUp = Rng.FRandRange(60.0f, 180.0f);
			FVector Away = (Center - CenterWorld).GetSafeNormal2D();
			if (Away.IsNearlyZero())
			{
				Away = FVector(FRotator(0.0f, Rng.FRandRange(0.0f, 360.0f), 0.0f).Vector());
			}
			Fall.Velocity = Away * Rng.FRandRange(40.0f, 140.0f) + FVector(0.0f, 0.0f, LaunchUp);

			FHitResult Hit;
			const bool bHasGround = bFound && TraceGround(State, Center, Center - FVector(0.0f, 0.0f, FallGroundSearchCm), Hit);
			if (bHasGround && StartPhysicsFall(State, Fall, Start))
			{
				continue;
			}
			if (!bHasGround)
			{
				AstrosolLogFailure(
					TEXT("AstrosolRockField fall physics"),
					TEXT("AstrosolRockField::SpawnBoulderDrops"),
					TEXT("No open start or terrain collision for a dropped rock, so it falls along a fixed arc"));
			}
			PlanFall(State, Fall, LaunchUp);
			StartFallingVisual(State, Fall);
			State.Falling.Add(Fall);
		}
	}

	void BeginFallExisting(FAstrosolRockFieldState& State, FAstrosolRockRecord& Rock)
	{
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		if (!VoxelWorld)
		{
			return;
		}
		for (const FAstrosolFallingRock& Existing : State.Falling)
		{
			if (Existing.bExisting && Existing.ExistingId == Rock.Id)
			{
				return;
			}
		}
		FDensityCache Cache;
		Cache.VoxelWorld = VoxelWorld;
		FVector Surface;
		FVector Normal;
		const FTransform Start = Rock.TrueTransform;
		const FVector Center = RockCenter(Rock.Shape, Start);
		if (!FindSurfaceBelow(Cache, Center, Surface, Normal))
		{
			return;
		}
		const AstrosolRockShapes::FShape& Info = AstrosolRockShapes::Shapes[Rock.Shape];
		const double Bottom = FBox(FVector(Info.Min), FVector(Info.Max)).TransformBy(Start).Min.Z;
		if (Bottom - Surface.Z < 8.0f)
		{
			return;
		}

		RemoveLiveInstance(State, Rock);
		Rock.bFalling = true;

		FAstrosolFallingRock Fall;
		Fall.Shape = Rock.Shape;
		Fall.Scale = Rock.Scale;
		Fall.Batch = State.NextBatch++;
		Fall.StartRotation = Start.GetRotation();
		Fall.Location = Start.GetLocation();
		Fall.SpinAxis = FVector::RightVector;
		Fall.SpinDegPerSec = 70.0f;
		Fall.LandTransform = SettleOnGround(Surface, Normal, Fall.StartRotation, Rock.Shape, Rock.Scale);
		Fall.Key = Rock.Key;
		Fall.ExistingId = Rock.Id;
		Fall.bExisting = true;
		// Give the edited terrain time to rebuild its collision.
		Fall.HoldSeconds = FallHoldSeconds;
		if (StartPhysicsFall(State, Fall, Start))
		{
			return;
		}
		Fall.HoldSeconds = 0.0f;
		PlanFall(State, Fall, 0.0f);
		StartFallingVisual(State, Fall);
		State.Falling.Add(Fall);
	}

	/** Ends a physics fall early and puts the rock on the ground under its last safe spot. */
	void RecoverFall(FAstrosolRockFieldState& State, FAstrosolFallingRock& Fall, const TCHAR* Why)
	{
		AstrosolLogFailure(
			TEXT("AstrosolRockField fall physics"),
			TEXT("AstrosolRockField::RecoverFall"),
			FString::Printf(TEXT("%s, so the rock was set on the ground below"), Why));
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		if (!VoxelWorld || !VoxelWorld->IsCreated())
		{
			return;
		}
		FDensityCache Cache;
		Cache.VoxelWorld = VoxelWorld;
		FTransform Rest;
		if (FindRest(State, Cache, Fall.LastSafe + FVector(0.0f, 0.0f, Fall.RadiusCm), Fall.StartRotation, Fall.Shape, Fall.Scale, Rest))
		{
			Fall.LandTransform = Rest;
		}
	}

	/** Watches one simulated rock. True when it should stop simulating. */
	bool TickPhysicsFall(FAstrosolRockFieldState& State, FAstrosolFallingRock& Fall, float DeltaTime)
	{
		UStaticMeshComponent* Comp = Fall.Mesh.Get();
		if (!Comp)
		{
			RecoverFall(State, Fall, TEXT("A falling rock lost its mesh"));
			return true;
		}
		if (Fall.HoldSeconds > 0.0f)
		{
			Fall.HoldSeconds -= DeltaTime;
			if (Fall.HoldSeconds > 0.0f)
			{
				return false;
			}
			FHitResult Hit;
			const bool bHit = TraceGround(State, Fall.LastSafe, Fall.LastSafe - FVector(0.0f, 0.0f, FallGroundSearchCm), Hit);
			if (bHit && Fall.Elapsed < 1.5f && Hit.ImpactPoint.Z > Fall.LandTransform.GetLocation().Z + 40.0f
				&& Hit.GetActor() != State.RockActor.Get())
			{
				// The old collision is still in place. Wait for the rebuilt one.
				Fall.Elapsed += FallHoldSeconds;
				Fall.HoldSeconds = FallHoldSeconds;
				return false;
			}
			Fall.Elapsed = 0.0f;
			if (!bHit)
			{
				// No terrain collision here, so use the fixed arc.
				Comp->DestroyComponent();
				Fall.bPhysics = false;
				PlanFall(State, Fall, 0.0f);
				StartFallingVisual(State, Fall);
				return false;
			}
			ReleasePhysics(Fall, Comp);
			return false;
		}

		Fall.Elapsed += DeltaTime;
		if (UWorld* World = Comp->GetWorld())
		{
			const float Extra = State.GravityCm + World->GetGravityZ();
			if (FMath::Abs(Extra) > 1.0f && Comp->IsAnyRigidBodyAwake())
			{
				Comp->AddForce(FVector(0.0f, 0.0f, -Extra), NAME_None, true);
			}
		}

		const FTransform Now = Comp->GetComponentTransform();
		const FVector Center = RockCenter(Fall.Shape, Now);
		const bool bStill = !Comp->IsAnyRigidBodyAwake()
			|| (Comp->GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(FallCalmSpeed)
				&& Comp->GetPhysicsAngularVelocityInDegrees().SizeSquared() < FMath::Square(FallCalmSpin));
		Fall.CalmSeconds = bStill ? Fall.CalmSeconds + DeltaTime : 0.0f;
		Fall.bCalm = Fall.CalmSeconds >= FallCalmSeconds;

		if (!Fall.bDamped && Fall.Elapsed > State.FallDampAfter)
		{
			// Rocks that keep rolling down a long slope slow to a stop.
			Fall.bDamped = true;
			Comp->SetLinearDamping(2.5f);
			Comp->SetAngularDamping(6.0f);
		}

		Fall.CheckSeconds -= DeltaTime;
		if (Fall.CheckSeconds <= 0.0f)
		{
			Fall.CheckSeconds = FallCheckSeconds;
			AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
			if (VoxelWorld && VoxelWorld->IsCreated())
			{
				FDensityCache Cache;
				Cache.VoxelWorld = VoxelWorld;
				FHitResult Hit;
				const bool bGroundBelow = TraceGround(State, Center + FVector(0.0f, 0.0f, Fall.RadiusCm),
					Center - FVector(0.0f, 0.0f, FallGroundSearchCm), Hit);
				if (bGroundBelow)
				{
					Fall.LastSafe = Center;
				}
				else if (Cache.AtWorld(Center + FVector(0.0f, 0.0f, 50.0f)) <= 0.0f || Center.Z < Fall.LastSafe.Z - 300.0f)
				{
					RecoverFall(State, Fall, TEXT("A falling rock passed through or left the terrain collision"));
					return true;
				}
			}
		}

		if (Fall.Elapsed > State.FallGiveUpAfter)
		{
			FHitResult Hit;
			if (TraceGround(State, Center + FVector(0.0f, 0.0f, Fall.RadiusCm), Center - FVector(0.0f, 0.0f, Fall.RadiusCm + 20.0f), Hit))
			{
				Fall.LandTransform = Now;
			}
			else
			{
				RecoverFall(State, Fall, TEXT("A falling rock did not come to rest in time"));
			}
			return true;
		}
		return false;
	}

	void CheckEdit(FAstrosolRockFieldState& State, const FVector& WorldPoint)
	{
		AVoxelWorld* VoxelWorld = State.VoxelWorld.Get();
		if (!VoxelWorld || !VoxelWorld->IsCreated())
		{
			return;
		}
		FDensityCache Cache;
		Cache.VoxelWorld = VoxelWorld;
		auto Check = [&](int32 Id)
		{
			FAstrosolRockRecord* Rock = FindRecord(State, Id);
			if (!Rock || !Rock->bLive)
			{
				return;
			}
			const double DistSq = FVector::DistSquared(Rock->TrueTransform.GetLocation(), WorldPoint);
			if (Rock->bBoulder)
			{
				if (DistSq <= FMath::Square(EditReachCm))
				{
					Rock->bHasUncovered = false;
				}
			}
			else if (DistSq <= FMath::Square(SupportReachCm) && SupportIsAir(State, Cache, *Rock))
			{
				BeginFallExisting(State, *Rock);
			}
		};

		const FVector Voxel = WorldToVoxel(VoxelWorld, WorldPoint);
		for (uint8 Group = 0; Group < 4; ++Group)
		{
			const int32 CellSize = State.CellSize[Group];
			const int32 CX = FloorDiv(FMath::FloorToInt32(Voxel.X), CellSize);
			const int32 CY = FloorDiv(FMath::FloorToInt32(Voxel.Y), CellSize);
			for (int32 Dy = -1; Dy <= 1; ++Dy)
			{
				for (int32 Dx = -1; Dx <= 1; ++Dx)
				{
					if (const FAstrosolLoadedCell* Loaded = LoadedGroup(State, Group).Find(MakeCellKey(FIntPoint(CX + Dx, CY + Dy))))
					{
						for (int32 Id : Loaded->RockIds)
						{
							Check(Id);
						}
					}
				}
			}
		}
		for (int32 Id : State.DroppedIds)
		{
			Check(Id);
		}
	}

	bool FindComp(FAstrosolRockFieldState& State, UInstancedStaticMeshComponent* Comp, int32& OutShape, int32& OutTier)
	{
		for (int32 Index = 0; Index < State.CompCount; ++Index)
		{
			const int32 Shape = State.CompShape[Index];
			const int32 Tier = State.CompTier[Index];
			if (State.ShapeComps[Shape][Tier] == Comp)
			{
				OutShape = Shape;
				OutTier = Tier;
				return true;
			}
		}
		return false;
	}
}

UAstrosolRockField* UAstrosolRockField::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	UWorld* World = WorldContext->GetWorld();
	if (!World && GEngine)
	{
		World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	}
	return World ? World->GetSubsystem<UAstrosolRockField>() : nullptr;
}

bool UAstrosolRockField::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UAstrosolRockField::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld())
	{
		return;
	}
	State = MakeShared<FAstrosolRockFieldState>();
	float GravityMs2 = AstrosolGameConfig::GetFloat(TEXT("gravity"), AstrosolRockField::DefaultGravityMs2);
	if (!FMath::IsFinite(GravityMs2) || GravityMs2 <= 0.0f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolRockField gravity"),
			TEXT("UAstrosolRockField::OnWorldBeginPlay"),
			FString::Printf(TEXT("gravity %.3f is not a usable downward acceleration; using %.3f"), GravityMs2, AstrosolRockField::DefaultGravityMs2));
		GravityMs2 = AstrosolRockField::DefaultGravityMs2;
	}
	GravityMs2 = FMath::Max(GravityMs2, AstrosolRockField::MinGravityMs2);
	State->GravityCm = GravityMs2 * 100.0f;
	const float FallTimeScale = FMath::Max(1.0f, FMath::Sqrt(AstrosolRockField::EarthGravityMs2 / GravityMs2));
	State->FallDampAfter = AstrosolRockField::FallDampAfterBase * FallTimeScale;
	State->FallGiveUpAfter = AstrosolRockField::FallGiveUpAfterBase * FallTimeScale;
	InWorld.GetTimerManager().SetTimer(
		State->StreamTimer, this, &UAstrosolRockField::OnStreamTimer, AstrosolRockField::StreamPeriod, true);
}

void UAstrosolRockField::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (State)
		{
			World->GetTimerManager().ClearTimer(State->StreamTimer);
		}
	}
	if (State)
	{
		AstrosolRockField::CancelJobs(*State);
		for (FAstrosolFallingRock& Fall : State->Falling)
		{
			if (UStaticMeshComponent* Comp = Fall.Mesh.Get())
			{
				Comp->DestroyComponent();
			}
		}
		State->Falling.Reset();
		if (AActor* Actor = State->RockActor.Get())
		{
			Actor->Destroy();
		}
		State.Reset();
	}
	Super::Deinitialize();
}

void UAstrosolRockField::OnStreamTimer()
{
	if (!State || State->bDisabled)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!AstrosolRockField::BindVoxelWorld(*State, World))
	{
		return;
	}
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Pawn)
	{
		return;
	}
	if (!AstrosolRockField::EnsureOwner(*State, World) || !AstrosolRockField::LoadMeshes(*State))
	{
		return;
	}

	AVoxelWorld* VoxelWorld = State->VoxelWorld.Get();
	const FVector PawnLoc = Pawn->GetActorLocation();
	const FVector PawnVoxel = AstrosolRockField::WorldToVoxel(VoxelWorld, PawnLoc);
	if (State->Layout)
	{
		State->Layout->SetFocus(FVector2D(PawnVoxel.X, PawnVoxel.Y));
	}

	if (!State->bReady)
	{
		State->bReady = true;
		for (int32 Shape = 0; Shape < AstrosolRockShapes::NumShapes; ++Shape)
		{
			for (int32 Tier = 0; Tier < AstrosolRockField::NumTiers; ++Tier)
			{
				AstrosolRockField::EnsureShapeComp(*State, Shape, Tier);
			}
		}
	}

	const double Now = World->GetTimeSeconds();
	for (int32 Index = State->RecheckEdits.Num() - 1; Index >= 0; --Index)
	{
		if (Now >= State->RecheckEdits[Index].Value)
		{
			AstrosolRockField::CheckEdit(*State, State->RecheckEdits[Index].Key);
			State->RecheckEdits.RemoveAtSwap(Index);
		}
	}

	const bool bCoverageChanged = State->Coverage ? State->Coverage->Refresh(VoxelWorld) : false;
	const bool bCoverageAvailable = State->Coverage && State->Coverage->IsAvailable();
	const bool bPawnMoved = !State->bHaveFocus
		|| FVector::DistSquared(PawnLoc, State->LastPawnLoc) >= FMath::Square(AstrosolRockField::PawnMoveRescanCm);
	if (bPawnMoved)
	{
		State->LastPawnLoc = PawnLoc;
		State->bHaveFocus = true;
	}

	AstrosolRockField::CollectReady(*State);
	AstrosolRockField::CollectReadySeats(*State);
	AstrosolRockField::ApplyReadySeats(*State);

	AstrosolRockField::LaunchNeeded(*State, PawnVoxel, PawnLoc);

	const bool bFullScan = bCoverageChanged || bPawnMoved || bCoverageAvailable != State->bCoverageWasAvailable
		|| State->bNeedVisualScan;
	const bool bRequery = bCoverageChanged || bCoverageAvailable != State->bCoverageWasAvailable;
	State->bCoverageWasAvailable = bCoverageAvailable;
	if (bFullScan)
	{
		AstrosolRockField::RefreshVisuals(*State, PawnLoc, Now, bRequery);
	}
	AstrosolRockField::LaunchSeatJob(*State);
}

bool UAstrosolRockField::FindRock(const FHitResult& Hit, FAstrosolRockInfo& OutInfo)
{
	OutInfo = FAstrosolRockInfo();
	if (!State || !State->bReady)
	{
		return false;
	}
	AActor* Owner = State->RockActor.Get();
	if (!Owner || Hit.GetActor() != Owner)
	{
		return false;
	}
	UInstancedStaticMeshComponent* Comp = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent());
	if (!Comp || Hit.Item == INDEX_NONE)
	{
		return false;
	}
	int32 Shape = INDEX_NONE;
	int32 Tier = INDEX_NONE;
	if (!AstrosolRockField::FindComp(*State, Comp, Shape, Tier) || Tier != static_cast<int32>(EAstrosolRockTier::Near))
	{
		return false;
	}
	if (!State->InstanceToId[Shape][Tier].IsValidIndex(Hit.Item))
	{
		return false;
	}
	const int32 Id = State->InstanceToId[Shape][Tier][Hit.Item];
	FAstrosolRockRecord* Rock = AstrosolRockField::FindRecord(*State, Id);
	if (!Rock || !Rock->bLive)
	{
		return false;
	}

	if (Rock->bBoulder && !Rock->bHasUncovered)
	{
		Rock->Uncovered = AstrosolRockField::ComputeUncovered(State->VoxelWorld.Get(), *Rock);
		Rock->bHasUncovered = true;
	}

	OutInfo.Id = Rock->Id;
	OutInfo.bBoulder = Rock->bBoulder;
	OutInfo.bSmall = Rock->Group == static_cast<uint8>(AstrosolRockShapes::EGroup::Small);
	const bool bBreccia = AstrosolRockShapes::Shapes[Rock->Shape].bBreccia;
	OutInfo.DropId = AstrosolItems::ItemIdFromKey(FName(bBreccia ? TEXT("breccia_rock") : TEXT("basalt_rock")));
	OutInfo.MineSeconds = AstrosolRockScatter::MineSeconds(State->Settings, Rock->Shape, Rock->Scale);
	OutInfo.Uncovered = Rock->bBoulder ? Rock->Uncovered : 1.0f;
	OutInfo.UncoveredNeeded = State->Settings.UncoverNeeded;
	return true;
}

bool UAstrosolRockField::BreakRock(int32 Id)
{
	if (!State)
	{
		return false;
	}
	FAstrosolRockRecord* Rock = AstrosolRockField::FindRecord(*State, Id);
	if (!Rock || AstrosolRockField::IsRockRemoved(*State, *Rock))
	{
		return false;
	}
	if (Rock->bBoulder && !Rock->bHasUncovered)
	{
		Rock->Uncovered = AstrosolRockField::ComputeUncovered(State->VoxelWorld.Get(), *Rock);
		Rock->bHasUncovered = true;
	}
	FAstrosolRockInfo Info;
	Info.bBoulder = Rock->bBoulder;
	Info.Uncovered = Rock->bBoulder ? Rock->Uncovered : 1.0f;
	Info.UncoveredNeeded = State->Settings.UncoverNeeded;
	if (!Info.CanMine())
	{
		return false;
	}

	const FAstrosolRockRecord Copy = *Rock;
	AstrosolRockField::RemoveLiveInstance(*State, *Rock);
	if (Copy.bDropped)
	{
		State->BrokenDropKeys.Add(Copy.Key);
		State->DroppedIds.Remove(Copy.Id);
	}
	else if (State->Layout && Copy.Layer != INDEX_NONE)
	{
		State->Layout->MarkRemoved(Copy.Layer, Copy.Key);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolRockField remove"),
			TEXT("UAstrosolRockField::BreakRock"),
			TEXT("World layout was missing, so the mined rock could not be marked removed"));
	}
	State->KeyToId.Remove(Copy.Key);
	State->MovedTransforms.Remove(Copy.Key);

	if (Copy.bBoulder)
	{
		AstrosolRockField::SpawnBoulderDrops(*State, Copy);
		const float Chance = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("boulder_sphalerite_chance"), 0.1f), 0.0f, 1.0f);
		const uint32 Roll = HashCombine(GetTypeHash(Copy.Key), 0x51e11u);
		if (static_cast<float>(Roll % 1000) / 1000.0f < Chance)
		{
			const EAstrosolItemId Sphalerite = AstrosolItems::ItemIdFromKey(FName(TEXT("sphalerite")));
			UWorld* World = State->RockActor.IsValid() ? State->RockActor->GetWorld() : nullptr;
			if (Sphalerite != EAstrosolItemId::None && World)
			{
				const FVector At = Copy.TrueTransform.GetLocation() + FVector(0.0f, 0.0f, 30.0f);
				AAstrosolPickup::SpawnAt(
					World,
					At,
					Sphalerite,
					TEXT("/Game/Astrosol/Items/Drops/Sphalerite/Meshes"),
					static_cast<int32>(Copy.Key & 1));
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolRockField sphalerite"),
					TEXT("UAstrosolRockField::BreakRock"),
					TEXT("A boulder rolled a sphalerite pickup, but the world or item id was missing"));
			}
		}
	}
	AstrosolRockField::FreeRock(*State, Copy.Id);
	return true;
}

void UAstrosolRockField::CopyBrokenDropKeys(TArray<uint64>& OutKeys) const
{
	OutKeys.Reset();
	if (State)
	{
		OutKeys = State->BrokenDropKeys.Array();
	}
}

void UAstrosolRockField::CopyDroppedRocks(TArray<uint64>& OutKeys, TArray<int32>& OutShapes, TArray<float>& OutScales, TArray<FTransform>& OutTransforms) const
{
	OutKeys.Reset();
	OutShapes.Reset();
	OutScales.Reset();
	OutTransforms.Reset();
	if (!State)
	{
		return;
	}
	for (int32 Id : State->DroppedIds)
	{
		if (const FAstrosolRockRecord* Rock = AstrosolRockField::FindRecord(*State, Id))
		{
			OutKeys.Add(Rock->Key);
			OutShapes.Add(Rock->Shape);
			OutScales.Add(Rock->Scale);
			OutTransforms.Add(Rock->TrueTransform);
		}
	}
}

void UAstrosolRockField::RestoreBrokenDropKeys(const TArray<uint64>& Keys)
{
	if (!State)
	{
		return;
	}
	for (uint64 Key : Keys)
	{
		State->BrokenDropKeys.Add(Key);
	}
}

void UAstrosolRockField::RestoreDroppedRocks(const TArray<uint64>& Keys, const TArray<int32>& Shapes, const TArray<float>& Scales, const TArray<FTransform>& Transforms)
{
	if (!State)
	{
		return;
	}
	const int32 Num = FMath::Min(Keys.Num(), FMath::Min(Shapes.Num(), FMath::Min(Scales.Num(), Transforms.Num())));
	for (int32 Index = 0; Index < Num; ++Index)
	{
		if (State->BrokenDropKeys.Contains(Keys[Index]) || State->KeyToId.Contains(Keys[Index]))
		{
			continue;
		}
		const int32 Id = AstrosolRockField::AllocRock(*State);
		FAstrosolRockRecord* RockPtr = AstrosolRockField::FindRecord(*State, Id);
		if (!RockPtr)
		{
			continue;
		}
		FAstrosolRockRecord& Rock = *RockPtr;
		Rock.Key = Keys[Index];
		Rock.Shape = Shapes[Index];
		Rock.Scale = Scales[Index];
		Rock.Rotation = Transforms[Index].GetRotation();
		Rock.TrueTransform = Transforms[Index];
		Rock.Transform = Transforms[Index];
		Rock.bBoulder = false;
		Rock.bDropped = true;
		Rock.bHasUncovered = true;
		Rock.Uncovered = 1.0f;
		Rock.Layer = INDEX_NONE;
		State->DroppedIds.Add(Id);
		State->KeyToId.Add(Rock.Key, Id);
		AstrosolRockField::ShowLanded(*State, Rock);
	}
}

void UAstrosolRockField::ApplySavedRemovals()
{
	if (!State)
	{
		return;
	}
	for (FAstrosolRockRecord& Rock : State->Rocks)
	{
		if (Rock.bUsed && AstrosolRockField::IsRockRemoved(*State, Rock) && Rock.bLive)
		{
			AstrosolRockField::RemoveLiveInstance(*State, Rock);
		}
	}
}

void UAstrosolRockField::NotifyTerrainEdited(const FVector& WorldPoint)
{
	if (!State || !State->VoxelWorld.IsValid())
	{
		return;
	}
	AstrosolRockField::CheckEdit(*State, WorldPoint);
	if (UWorld* World = GetWorld())
	{
		State->RecheckEdits.Add(TPair<FVector, double>(WorldPoint, World->GetTimeSeconds() + AstrosolRockField::EditRecheckSeconds));
	}
}

AActor* UAstrosolRockField::GetRockActor() const
{
	return State ? State->RockActor.Get() : nullptr;
}

void UAstrosolRockField::Tick(float DeltaTime)
{
	if (!State || State->Falling.Num() == 0)
	{
		return;
	}
	// Drops from one boulder rest on each other, so they stop simulating together.
	TSet<int32, DefaultKeyFuncs<int32>, TInlineSetAllocator<8>> Moving;
	for (int32 Index = State->Falling.Num() - 1; Index >= 0; --Index)
	{
		FAstrosolFallingRock& Fall = State->Falling[Index];
		if (!Fall.bPhysics)
		{
			continue;
		}
		if (AstrosolRockField::TickPhysicsFall(*State, Fall, DeltaTime))
		{
			AstrosolRockField::FinishFalling(*State, Fall);
			State->Falling.RemoveAt(Index);
		}
		else if (Fall.bPhysics && !Fall.bCalm)
		{
			Moving.Add(Fall.Batch);
		}
	}

	for (int32 Index = State->Falling.Num() - 1; Index >= 0; --Index)
	{
		FAstrosolFallingRock& Fall = State->Falling[Index];
		if (Fall.bPhysics)
		{
			UStaticMeshComponent* Comp = Fall.Mesh.Get();
			if (!Comp || !Fall.bCalm)
			{
				continue;
			}
			const FTransform Rest = Comp->GetComponentTransform();
			if (Moving.Contains(Fall.Batch))
			{
				// A rock lying straight on the ground can stop early. One lying on another drop waits.
				if (Fall.CalmSeconds < 1.0f)
				{
					continue;
				}
				const FVector Center = AstrosolRockField::RockCenter(Fall.Shape, Rest);
				FHitResult Hit;
				if (!AstrosolRockField::TraceGround(*State, Center, Center - FVector(0.0f, 0.0f, Fall.RadiusCm + 5.0f), Hit))
				{
					continue;
				}
			}
			Fall.LandTransform = Rest;
			AstrosolRockField::FinishFalling(*State, Fall);
			State->Falling.RemoveAt(Index);
			continue;
		}
		Fall.Elapsed += DeltaTime;
		Fall.SpinAngle += Fall.SpinDegPerSec * DeltaTime;
		if (Fall.Elapsed < Fall.Duration)
		{
			const float Alpha = Fall.Elapsed / Fall.Duration;
			const FVector Land = Fall.LandTransform.GetLocation();
			Fall.Location = FMath::Lerp(Fall.StartLocation, Land, Alpha);
			Fall.Location.Z = Fall.StartLocation.Z + Fall.LaunchUp * Fall.Elapsed - 0.5f * State->GravityCm * Fall.Elapsed * Fall.Elapsed;
			const FQuat Tumble = FQuat(Fall.SpinAxis, FMath::DegreesToRadians(Fall.SpinAngle)) * Fall.StartRotation;
			const FQuat Rot = FQuat::Slerp(Tumble, Fall.LandTransform.GetRotation(), FMath::SmoothStep(0.6f, 1.0f, Alpha));
			if (UStaticMeshComponent* Comp = Fall.Mesh.Get())
			{
				Comp->SetWorldTransform(FTransform(Rot, Fall.Location, FVector(Fall.Scale)));
			}
		}
		else
		{
			AstrosolRockField::FinishFalling(*State, Fall);
			State->Falling.RemoveAt(Index);
		}
	}
}

bool UAstrosolRockField::IsTickable() const
{
	return State && State->Falling.Num() > 0;
}

TStatId UAstrosolRockField::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAstrosolRockField, STATGROUP_Tickables);
}
