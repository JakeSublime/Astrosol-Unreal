#include "AstrosolShelter.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolSkyRig.h"
#include "AstrosolTerrainShadow.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Tasks/Task.h"
#include "VoxelData/VoxelData.h"
#include "VoxelData/VoxelDataLock.h"
#include "VoxelIntBox.h"
#include "VoxelItemStack.h"
#include "VoxelWorld.h"

#include <atomic>

namespace AstrosolShelter
{
	constexpr int32 FanCount = 9;
	constexpr int32 RingCount = 8;
	constexpr float RingReachM = 6.0f;
	constexpr float SkyMarginM = 2.0f;
	// Matches AAstrosolSkyRig::ClampLightAim. Heat still runs from -4 deg, but a
	// lamp aimed below the horizon would drive the chest ray into the ground.
	constexpr float LampMinElevationDeg = 0.5f;
	constexpr float CollisionStartSkipCm = 12.0f;
	constexpr int32 MaxLampWalkSamples = 192;
	constexpr int32 MaxCoverWalkSamples = 256;
	constexpr int32 MaxApertureSamplesPerRay = 48;

	struct FCurvePoint
	{
		float DepthM = 0.0f;
		float TempC = -20.0f;
	};

	struct FSettings
	{
		float NearbyReachM = 2.0f;
		float ShadeReflect = 0.18f;
		float CoverBlendM = 20.0f;
		float ShaftBlendM = 12.0f;
		float ShaftEnclosureStart = 0.35f;
		float ShaftEnclosureFull = 0.85f;
		int32 ChimneySampleRadius = 2;
		float ChimneyClosed = 0.06f;
		float ChimneyOpen = 0.22f;
		float PitWallReachM = 24.0f;
		float PitAspectStart = 0.5f;
		float PitAspectFull = 3.5f;
		float PitFullDepthM = 80.0f;
		float OcclusionM = 64.0f;
		float CollisionM = 48.0f;
		float RefreshMoveM = 1.0f;
		float RefreshSeconds = 1.0f;
		float LightDirDeg = 0.5f;
		float HeightBiasCm = 75.0f;
		float UndergroundFallbackC = -20.0f;
		TArray<FCurvePoint> Curve;
	};

	struct FLampCollision
	{
		bool bChestBlocked = false;
		bool bNearbyBlocked[RingCount] = {};
	};

	FSettings ReadSettings()
	{
		FSettings S;
		S.NearbyReachM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shade_nearby_reach"), 2.0f), 0.0f);
		S.ShadeReflect = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("shade_reflect"), 0.18f), 0.0f, 1.0f);
		S.CoverBlendM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("cover_blend_distance"), 20.0f), 0.0f);
		S.ShaftBlendM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shaft_blend_distance"), 12.0f), 0.0f);
		S.ShaftEnclosureStart = AstrosolGameConfig::GetFloat(TEXT("shaft_enclosure_start"), 0.35f);
		S.ShaftEnclosureFull = AstrosolGameConfig::GetFloat(TEXT("shaft_enclosure_full"), 0.85f);
		S.ChimneySampleRadius = FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("chimney_sample_radius"), 2), 0, 8);
		S.ChimneyClosed = AstrosolGameConfig::GetFloat(TEXT("chimney_closed"), 0.06f);
		S.ChimneyOpen = AstrosolGameConfig::GetFloat(TEXT("chimney_open"), 0.22f);
		S.PitWallReachM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("pit_wall_reach"), 24.0f), 1.0f);
		S.PitAspectStart = AstrosolGameConfig::GetFloat(TEXT("pit_aspect_start"), 0.5f);
		S.PitAspectFull = AstrosolGameConfig::GetFloat(TEXT("pit_aspect_full"), 3.5f);
		S.PitFullDepthM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("pit_full_depth"), 80.0f), 0.0f);
		S.OcclusionM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shade_occlusion_m"), 64.0f), 8.0f);
		S.CollisionM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shade_collision_m"), 48.0f), 8.0f);
		S.RefreshMoveM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shade_refresh_move_m"), 1.0f), 0.1f);
		S.RefreshSeconds = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shade_refresh_seconds"), 1.0f), 0.25f);
		S.LightDirDeg = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shade_light_dir_deg"), 0.5f), 0.05f);
		S.HeightBiasCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("shade_height_bias_cm"), 75.0f), 0.0f);
		S.UndergroundFallbackC = AstrosolGameConfig::GetFloat(TEXT("underground_c"), -20.0f);

		const float DefaultDepth[4] = { 0.0f, 500.0f, 1000.0f, 2000.0f };
		const float DefaultTemp[4] = { -20.0f, 30.0f, 75.0f, 225.0f };
		S.Curve.Reset();
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const FString DepthKey = FString::Printf(TEXT("underground_depth_m_%d"), Index);
			const FString TempKey = FString::Printf(TEXT("underground_c_%d"), Index);
			const float Missing = TNumericLimits<float>::Max();
			const float Depth = AstrosolGameConfig::GetFloat(*DepthKey, Missing);
			const float Temp = AstrosolGameConfig::GetFloat(*TempKey, Missing);
			if (Depth == Missing && Temp == Missing)
			{
				if (Index < 4)
				{
					FCurvePoint Point;
					Point.DepthM = DefaultDepth[Index];
					Point.TempC = DefaultTemp[Index];
					S.Curve.Add(Point);
					continue;
				}
				break;
			}
			if (Depth == Missing || Temp == Missing)
			{
				AstrosolLogFailure(
					TEXT("AstrosolShelter curve"),
					TEXT("AstrosolShelter::ReadSettings"),
					FString::Printf(TEXT("Underground curve point %d is missing depth or temperature"), Index));
				break;
			}
			FCurvePoint Point;
			Point.DepthM = Depth;
			Point.TempC = Temp;
			S.Curve.Add(Point);
		}
		if (S.Curve.Num() == 0)
		{
			FCurvePoint Point;
			Point.DepthM = 0.0f;
			Point.TempC = S.UndergroundFallbackC;
			S.Curve.Add(Point);
		}
		return S;
	}

	float UndergroundTempC(const FSettings& Settings, float DepthM)
	{
		if (Settings.Curve.Num() == 0)
		{
			return Settings.UndergroundFallbackC;
		}
		if (DepthM <= Settings.Curve[0].DepthM)
		{
			return Settings.Curve[0].TempC;
		}
		for (int32 Index = 1; Index < Settings.Curve.Num(); ++Index)
		{
			const FCurvePoint& A = Settings.Curve[Index - 1];
			const FCurvePoint& B = Settings.Curve[Index];
			if (DepthM <= B.DepthM)
			{
				const float Span = B.DepthM - A.DepthM;
				const float T = Span > KINDA_SMALL_NUMBER ? (DepthM - A.DepthM) / Span : 1.0f;
				return FMath::Lerp(A.TempC, B.TempC, FMath::Clamp(T, 0.0f, 1.0f));
			}
		}
		return Settings.Curve.Last().TempC;
	}

	FVector FanDirection(int32 Index)
	{
		if (Index <= 0)
		{
			return FVector::UpVector;
		}
		const float Angle = 2.0f * PI * static_cast<float>(Index - 1) / static_cast<float>(FanCount - 1);
		return FVector(FMath::Sin(Angle) * 0.45f, FMath::Cos(Angle) * 0.45f, 1.0f).GetSafeNormal();
	}

	FVector RingDirection(int32 Index)
	{
		const float Angle = 2.0f * PI * static_cast<float>(Index) / static_cast<float>(RingCount);
		return FVector(FMath::Sin(Angle), FMath::Cos(Angle), 0.0f);
	}

	float RoofBlend(float CoverM, float SkyCover, float Openness, float BlendM)
	{
		if (BlendM <= 0.0f)
		{
			return 0.0f;
		}
		float Covered = FMath::SmoothStep(0.0f, BlendM, CoverM) * FMath::Clamp(SkyCover, 0.0f, 1.0f);
		if (SkyCover < 0.5f)
		{
			Covered *= FMath::Clamp(1.0f - Openness, 0.0f, 1.0f);
		}
		return FMath::Clamp(Covered, 0.0f, 1.0f);
	}

	float PitBlend(float DepthM, float WidthM, const FSettings& Settings)
	{
		if (DepthM <= 0.0f)
		{
			return 0.0f;
		}
		if (Settings.PitFullDepthM > 0.0f && DepthM >= Settings.PitFullDepthM)
		{
			return 1.0f;
		}
		if (WidthM <= 0.0f)
		{
			return 0.0f;
		}
		const float Aspect = DepthM / WidthM;
		if (Aspect <= Settings.PitAspectStart)
		{
			return 0.0f;
		}
		if (Settings.PitAspectFull <= Settings.PitAspectStart)
		{
			return 1.0f;
		}
		return FMath::Clamp(FMath::SmoothStep(Settings.PitAspectStart, Settings.PitAspectFull, Aspect), 0.0f, 1.0f);
	}

	float EnclosureTightness(float Openness, const FSettings& Settings)
	{
		const float Enclosure = FMath::Clamp(1.0f - Openness, 0.0f, 1.0f);
		if (Enclosure <= Settings.ShaftEnclosureStart)
		{
			return 0.0f;
		}
		if (Settings.ShaftEnclosureFull <= Settings.ShaftEnclosureStart)
		{
			return 1.0f;
		}
		return FMath::SmoothStep(Settings.ShaftEnclosureStart, Settings.ShaftEnclosureFull, Enclosure);
	}

	float ChimneyVent(float Aperture, const FSettings& Settings)
	{
		if (Aperture <= Settings.ChimneyClosed)
		{
			return 0.0f;
		}
		if (Settings.ChimneyOpen <= Settings.ChimneyClosed || Aperture >= Settings.ChimneyOpen)
		{
			return 1.0f;
		}
		return FMath::SmoothStep(Settings.ChimneyClosed, Settings.ChimneyOpen, Aperture);
	}

	float ShaftBlend(float DepthM, float Openness, float Aperture, const FSettings& Settings)
	{
		if (Settings.ShaftBlendM <= 0.0f)
		{
			return 0.0f;
		}
		const float Tightness = EnclosureTightness(Openness, Settings);
		if (Tightness <= 0.0f)
		{
			return 0.0f;
		}
		const float Raw = Tightness * FMath::SmoothStep(0.0f, Settings.ShaftBlendM, DepthM);
		return FMath::Clamp(Raw * (1.0f - ChimneyVent(Aperture, Settings)), 0.0f, 1.0f);
	}

	FVector ClampLampAim(const FVector& TowardLight)
	{
		FVector Dir = TowardLight.GetSafeNormal();
		if (Dir.SizeSquared() < 0.000001f)
		{
			return FVector::UpVector;
		}
		const float MinElev = FMath::DegreesToRadians(LampMinElevationDeg);
		const float Elev = FMath::Asin(FMath::Clamp(Dir.Z, -1.0f, 1.0f));
		if (Elev >= MinElev)
		{
			return Dir;
		}
		FVector Horizontal(Dir.X, Dir.Y, 0.0f);
		if (Horizontal.SizeSquared() < 0.000001f)
		{
			Horizontal = FVector::ForwardVector;
		}
		Horizontal = Horizontal.GetSafeNormal();
		return (Horizontal * FMath::Cos(MinElev) + FVector::UpVector * FMath::Sin(MinElev)).GetSafeNormal();
	}

	bool CollisionRayBlocked(UWorld* World, const FVector& Start, const FVector& Dir, float DistanceCm, AActor* Ignore)
	{
		if (!World || Dir.SizeSquared() < 0.000001f || DistanceCm <= CollisionStartSkipCm)
		{
			return false;
		}
		const FVector Normal = Dir.GetSafeNormal();
		// Start a short step along the lamp so a chest that sits in the first
		// voxel of a slope does not report the ground as shade.
		const FVector TraceStart = Start + Normal * CollisionStartSkipCm;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolShelterRay), true, Ignore);
		FHitResult Hit;
		return World->LineTraceSingleByChannel(Hit, TraceStart, Start + Normal * DistanceCm, ECC_WorldStatic, Params);
	}

	AAstrosolSkyRig* FindSky(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	AVoxelWorld* FindVoxelWorld(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	FVector ChestWorld(AActor* Owner)
	{
		if (const AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(Owner))
		{
			if (const UCameraComponent* Camera = Character->GetFirstPersonCamera())
			{
				return Camera->GetComponentLocation();
			}
		}
		return Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
	}
}

struct FAstrosolShelterJob
{
	UE::Tasks::FTask Task;
	std::atomic<bool> bCancel{ false };
	std::atomic<bool> bDone{ false };

	AstrosolShelter::FSettings Settings;
	FVector Chest = FVector::ZeroVector;
	FVector SunDir = FVector::UpVector;
	FVector GiantDir = FVector::UpVector;
	float SunLamp = 0.0f;
	float GiantLamp = 0.0f;
	AstrosolShelter::FLampCollision SunCollision;
	AstrosolShelter::FLampCollision GiantCollision;

	TVoxelSharedPtr<FVoxelData> VoxelData;
	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> Heights;
	FTransform VoxelToWorld = FTransform::Identity;
	FVector WorldOffset = FVector::ZeroVector;
	double VoxelSize = 100.0;

	FAstrosolShelterSample Result;
	bool bFailed = false;
};

struct FAstrosolShelter::FState
{
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<AActor> Owner;
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TSharedPtr<FAstrosolShelterJob, ESPMode::ThreadSafe> Job;
	AstrosolShelter::FSettings Settings;
	FVector LastChest = FVector::ZeroVector;
	FVector LastSunDir = FVector::ZeroVector;
	FVector LastGiantDir = FVector::ZeroVector;
	float SecondsSinceSample = 1000.0f;
	bool bHaveSamplePose = false;
	bool bLoggedSky = false;
	bool bLoggedVoxel = false;
	bool bLoggedGenerator = false;
	bool bShutdown = false;
};

namespace AstrosolShelter
{
	FVector WorldToVoxel(const FAstrosolShelterJob& Job, const FVector& WorldCm)
	{
		return Job.VoxelToWorld.InverseTransformPosition(WorldCm) / Job.VoxelSize - Job.WorldOffset;
	}

	FVector VoxelToWorldCm(const FAstrosolShelterJob& Job, const FVector& Voxel)
	{
		return Job.VoxelToWorld.TransformPosition((Voxel + Job.WorldOffset) * Job.VoxelSize);
	}

	float MetersPerVoxel(const FAstrosolShelterJob& Job)
	{
		return static_cast<float>(Job.VoxelSize * 0.01);
	}

	bool VoxelSolid(const FAstrosolShelterJob& Job, FVoxelData& Data, const FVoxelIntBox& LockBounds, int32 X, int32 Y, int32 Z)
	{
		if (LockBounds.Contains(X, Y, Z))
		{
			return !Data.GetValue(X, Y, Z, 0).IsEmpty();
		}
		// Outside the lock, edited voxels are unknown. Generated density still
		// sees terrain and caves, so a walk that leaves the box does not read as air.
		if (!Job.Generator)
		{
			return false;
		}
		return Job.Generator->GetValue(X, Y, Z, 0, FVoxelItemStack::Empty) <= 0.0f;
	}

	bool SampleSolidAtWorld(const FAstrosolShelterJob& Job, FVoxelData& Data, const FVoxelIntBox& LockBounds, const FVector& World)
	{
		const FVector Voxel = WorldToVoxel(Job, World);
		const int32 X = FMath::RoundToInt32(Voxel.X);
		const int32 Y = FMath::RoundToInt32(Voxel.Y);
		const int32 Z = FMath::RoundToInt32(Voxel.Z);
		return VoxelSolid(Job, Data, LockBounds, X, Y, Z);
	}

	float SurfaceHeightVoxels(const FAstrosolShelterJob& Job, float VoxelX, float VoxelY)
	{
		if (!Job.Generator)
		{
			return 0.0f;
		}
		return Job.Generator->SampleHeightUncached(VoxelX, VoxelY);
	}

	float DepthBelowSurfaceM(const FAstrosolShelterJob& Job, const FVector& Chest)
	{
		const FVector Voxel = WorldToVoxel(Job, Chest);
		const float Surface = SurfaceHeightVoxels(Job, Voxel.X, Voxel.Y);
		return FMath::Max(0.0f, (Surface - static_cast<float>(Voxel.Z)) * MetersPerVoxel(Job));
	}

	bool HeightMapBlocks(
		const FAstrosolShelterJob& Job,
		const FVector& Origin,
		const FVector& Direction,
		float StartCm)
	{
		if (!Job.Heights || Job.Heights->Size < 2)
		{
			return false;
		}
		const FAstrosolTerrainHeights& Map = *Job.Heights;
		const FVector Dir = Direction.GetSafeNormal();
		if (Dir.SizeSquared() < 0.000001f)
		{
			return false;
		}

		const FVector3f Start = Map.ToGrid(Origin);
		if (!Map.Contains(Start.X, Start.Y))
		{
			return false;
		}

		// Compare against the generated surface, not the shadow map. Cave openings
		// lower that map, and a crater-floor chest can sit near a coarse texel.
		const FVector OriginVoxel = WorldToVoxel(Job, Origin);
		const float GeneratedZ = SurfaceHeightVoxels(Job, OriginVoxel.X, OriginVoxel.Y);
		const bool bUnderground = OriginVoxel.Z < GeneratedZ - 0.5f;
		// IsRayBlocked skips 36 m on the surface and 10 m in a dug hole. Nearby cover is
		// already decided by collision and voxels, so this march starts after that walk.
		// Underground still starts after the voxel walk, and never uses the lighting skip.
		const float FirstCm = FMath::Max(StartCm, bUnderground ? 100.0f : 200.0f);
		const float Horiz = FMath::Max(FMath::Sqrt(Dir.X * Dir.X + Dir.Y * Dir.Y), 0.05f);
		const float StepCm = Map.TexelCm / Horiz;
		const FVector3f GridDir(Dir.X / Map.TexelCm, Dir.Y / Map.TexelCm, Dir.Z);

		for (float Travel = FirstCm; Travel < 200000.0f; Travel += StepCm)
		{
			const FVector3f Point = Start + GridDir * Travel;
			if (Dir.Z >= 0.0f && Point.Z > Map.MaxHeight + Job.Settings.HeightBiasCm)
			{
				return false;
			}
			if (!Map.Contains(Point.X, Point.Y))
			{
				return Dir.Z < 0.0f;
			}
			if (Point.Z + Job.Settings.HeightBiasCm < Map.Sample(Point.X, Point.Y))
			{
				return true;
			}
		}
		return false;
	}

	bool VoxelRayHits(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& Origin,
		const FVector& Direction,
		float DistanceM,
		bool& bOutPassedSurfaceInAir)
	{
		bOutPassedSurfaceInAir = false;
		const FVector Dir = Direction.GetSafeNormal();
		if (Dir.SizeSquared() < 0.000001f || DistanceM <= 0.0f)
		{
			return false;
		}

		const float StepM = FMath::Max(MetersPerVoxel(Job), 0.5f);
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32(DistanceM / StepM), 1, MaxLampWalkSamples);
		FIntVector Last(MAX_int32, MAX_int32, MAX_int32);
		const FVector OriginVoxel = WorldToVoxel(Job, Origin);
		const float OriginSurface = SurfaceHeightVoxels(Job, OriginVoxel.X, OriginVoxel.Y);
		const bool bStartedBelow = OriginVoxel.Z < OriginSurface - 0.5f;

		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			if (Job.bCancel.load(std::memory_order_relaxed))
			{
				return true;
			}
			const float DistM = FMath::Min(static_cast<float>(Step) * StepM, DistanceM);
			const FVector Sample = Origin + Dir * (DistM * 100.0f);
			const FVector Voxel = WorldToVoxel(Job, Sample);
			const FIntVector Cell(
				FMath::RoundToInt32(Voxel.X),
				FMath::RoundToInt32(Voxel.Y),
				FMath::RoundToInt32(Voxel.Z));
			if (Cell == Last)
			{
				continue;
			}
			Last = Cell;
			if (VoxelSolid(Job, Data, LockBounds, Cell.X, Cell.Y, Cell.Z))
			{
				return true;
			}
			if (bStartedBelow)
			{
				const float Surface = SurfaceHeightVoxels(Job, Voxel.X, Voxel.Y);
				if (Voxel.Z >= Surface)
				{
					bOutPassedSurfaceInAir = true;
				}
			}
		}
		return false;
	}

	bool LampRayBlocked(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& Origin,
		const FVector& Direction,
		bool bCollisionBlocked)
	{
		if (bCollisionBlocked)
		{
			return true;
		}
		const FVector Voxel = WorldToVoxel(Job, Origin);
		const float Surface = SurfaceHeightVoxels(Job, Voxel.X, Voxel.Y);
		const bool bBelowSurface = Voxel.Z < Surface - 0.5f;
		float WalkM = Job.Settings.OcclusionM;
		if (bBelowSurface)
		{
			// An open ravine or shaft can stay below the generated surface for more
			// than 64 m along a low lamp. Keep walking voxels until the ray can
			// climb out, then let the height map take distant rims.
			const float Rise = FMath::Max(Direction.GetSafeNormal().Z, 0.08f);
			const float DepthM = FMath::Max(0.0f, (Surface - static_cast<float>(Voxel.Z)) * MetersPerVoxel(Job));
			WalkM = FMath::Clamp(DepthM / Rise + 8.0f, Job.Settings.OcclusionM, static_cast<float>(MaxLampWalkSamples));
		}

		bool bPassedSurface = false;
		if (VoxelRayHits(Job, Data, LockBounds, Origin, Direction, WalkM, bPassedSurface))
		{
			return true;
		}
		(void)bPassedSurface;

		return HeightMapBlocks(Job, Origin, Direction, WalkM * 100.0f);
	}

	float NearbyLitFraction(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& LampDir,
		const AstrosolShelter::FLampCollision& Collision)
	{
		int32 Open = 0;
		int32 Lit = 0;
		for (int32 Index = 0; Index < RingCount; ++Index)
		{
			const FVector Point = Job.Chest + RingDirection(Index) * (Job.Settings.NearbyReachM * 100.0f);
			if (SampleSolidAtWorld(Job, Data, LockBounds, Point))
			{
				continue;
			}
			++Open;
			if (!LampRayBlocked(Job, Data, LockBounds, Point, LampDir, Collision.bNearbyBlocked[Index]))
			{
				++Lit;
			}
		}
		return Open > 0 ? static_cast<float>(Lit) / static_cast<float>(Open) : 0.0f;
	}

	float MeasureVisibility(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& LampDir,
		float LampFraction,
		const AstrosolShelter::FLampCollision& Collision)
	{
		if (LampFraction <= 0.0f)
		{
			return 1.0f;
		}
		if (LampDir.SizeSquared() < 0.000001f)
		{
			return 0.0f;
		}
		if (!LampRayBlocked(Job, Data, LockBounds, Job.Chest, LampDir, Collision.bChestBlocked))
		{
			return 1.0f;
		}
		return Job.Settings.ShadeReflect * NearbyLitFraction(Job, Data, LockBounds, LampDir, Collision);
	}

	int32 CoverThickness(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& Origin,
		const FVector& Direction,
		int32 CoverLimit)
	{
		const FVector Dir = Direction.GetSafeNormal();
		if (Dir.SizeSquared() < 0.000001f)
		{
			return 0;
		}

		const FVector OriginVoxel = WorldToVoxel(Job, Origin);
		const FIntVector OriginCell(
			FMath::RoundToInt32(OriginVoxel.X),
			FMath::RoundToInt32(OriginVoxel.Y),
			FMath::RoundToInt32(OriginVoxel.Z));
		const float OriginSurface = SurfaceHeightVoxels(Job, OriginVoxel.X, OriginVoxel.Y);
		float MinH = 0.0f;
		float MaxH = 0.0f;
		if (Job.Generator)
		{
			Job.Generator->GetHeightLimits(MinH, MaxH);
		}
		const float CapZ = MaxH + SkyMarginM / FMath::Max(MetersPerVoxel(Job), 0.01f);

		int32 Solids = 0;
		int32 AirRun = 0;
		FIntVector Last(MAX_int32, MAX_int32, MAX_int32);
		int32 MaxSteps = CoverLimit + 2;
		if (Dir.Z > 0.000001f)
		{
			const float RiseM = FMath::Max(0.0f, (CapZ - static_cast<float>(OriginVoxel.Z)) * MetersPerVoxel(Job));
			MaxSteps = FMath::CeilToInt32(RiseM / Dir.Z) + CoverLimit + 2;
		}
		MaxSteps = FMath::Clamp(MaxSteps, 1, MaxCoverWalkSamples);
		const float StepM = FMath::Max(MetersPerVoxel(Job), 0.5f);

		for (int32 Step = 1; Step <= MaxSteps; ++Step)
		{
			if (Job.bCancel.load(std::memory_order_relaxed))
			{
				return Solids;
			}
			const FVector Sample = Origin + Dir * (static_cast<float>(Step) * StepM * 100.0f);
			const FVector Voxel = WorldToVoxel(Job, Sample);
			if (Voxel.Z > CapZ)
			{
				return Solids;
			}
			const FIntVector Cell(
				FMath::RoundToInt32(Voxel.X),
				FMath::RoundToInt32(Voxel.Y),
				FMath::RoundToInt32(Voxel.Z));
			if (Cell == Last)
			{
				continue;
			}
			Last = Cell;
			if (!VoxelSolid(Job, Data, LockBounds, Cell.X, Cell.Y, Cell.Z))
			{
				if (Solids > 0)
				{
					++AirRun;
					if (AirRun >= 2)
					{
						return Solids;
					}
				}
				const float Surface = SurfaceHeightVoxels(Job, Voxel.X, Voxel.Y);
				if (Voxel.Z >= Surface)
				{
					if (Solids > 0)
					{
						return Solids;
					}
					if (OriginVoxel.Z < OriginSurface)
					{
						return Solids;
					}
				}
				continue;
			}
			if (Cell.Z <= OriginCell.Z && Solids == 0)
			{
				return 0;
			}
			++Solids;
			AirRun = 0;
			if (Solids >= CoverLimit)
			{
				return Solids;
			}
		}
		return Solids;
	}

	bool HorizontalRayClear(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& Origin,
		const FVector& Direction,
		float ReachM)
	{
		bool bUnused = false;
		return !VoxelRayHits(Job, Data, LockBounds, Origin, Direction, ReachM, bUnused);
	}

	float WallDistanceM(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& Origin,
		const FVector& Direction,
		float ReachM)
	{
		const FVector Dir = Direction.GetSafeNormal();
		const float StepM = FMath::Max(MetersPerVoxel(Job), 0.5f);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(ReachM / StepM));
		FIntVector Last(MAX_int32, MAX_int32, MAX_int32);
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const float DistM = FMath::Min(static_cast<float>(Step) * StepM, ReachM);
			const FVector Voxel = WorldToVoxel(Job, Origin + Dir * (DistM * 100.0f));
			const FIntVector Cell(
				FMath::RoundToInt32(Voxel.X),
				FMath::RoundToInt32(Voxel.Y),
				FMath::RoundToInt32(Voxel.Z));
			if (Cell == Last)
			{
				continue;
			}
			Last = Cell;
			if (VoxelSolid(Job, Data, LockBounds, Cell.X, Cell.Y, Cell.Z))
			{
				return DistM;
			}
		}
		return ReachM;
	}

	float MeasurePitWidth(const FAstrosolShelterJob& Job, FVoxelData& Data, const FVoxelIntBox& LockBounds)
	{
		float Distances[RingCount];
		for (int32 Index = 0; Index < RingCount; ++Index)
		{
			Distances[Index] = WallDistanceM(Job, Data, LockBounds, Job.Chest, RingDirection(Index), Job.Settings.PitWallReachM);
		}
		float WidthSum = 0.0f;
		const int32 Pairs = RingCount / 2;
		for (int32 Index = 0; Index < Pairs; ++Index)
		{
			WidthSum += Distances[Index] + Distances[Index + Pairs];
		}
		return WidthSum / static_cast<float>(Pairs);
	}

	float RayFreeDistanceM(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		const FVector& Origin,
		const FVector& Direction,
		float DistanceM)
	{
		const FVector Dir = Direction.GetSafeNormal();
		const float StepM = FMath::Max3(MetersPerVoxel(Job), 0.5f, DistanceM / static_cast<float>(MaxApertureSamplesPerRay));
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32(DistanceM / StepM), 1, MaxApertureSamplesPerRay);
		FIntVector Last(MAX_int32, MAX_int32, MAX_int32);
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const float DistM = FMath::Min(static_cast<float>(Step) * StepM, DistanceM);
			const FVector Sample = Origin + Dir * (DistM * 100.0f);
			const FVector Voxel = WorldToVoxel(Job, Sample);
			const FIntVector Cell(
				FMath::RoundToInt32(Voxel.X),
				FMath::RoundToInt32(Voxel.Y),
				FMath::RoundToInt32(Voxel.Z));
			if (Cell == Last)
			{
				continue;
			}
			Last = Cell;
			if (VoxelSolid(Job, Data, LockBounds, Cell.X, Cell.Y, Cell.Z))
			{
				return DistM;
			}
		}
		return DistanceM;
	}

	float MeasureSkyAperture(
		const FAstrosolShelterJob& Job,
		FVoxelData& Data,
		const FVoxelIntBox& LockBounds,
		float DepthM)
	{
		const int32 Radius = Job.Settings.ChimneySampleRadius;
		if (Radius < 0)
		{
			return 0.0f;
		}
		if (DepthM <= 0.5f)
		{
			return 1.0f;
		}
		const float ReachM = DepthM + 4.0f;
		int32 Clears = 0;
		int32 Total = 0;
		for (int32 Y = -Radius; Y <= Radius; ++Y)
		{
			for (int32 X = -Radius; X <= Radius; ++X)
			{
				++Total;
				const FVector Target = Job.Chest + FVector(static_cast<float>(X) * 100.0f, static_cast<float>(Y) * 100.0f, (DepthM + 1.0f) * 100.0f);
				const FVector Offset = Target - Job.Chest;
				if (Offset.SizeSquared() < 0.000001f)
				{
					++Clears;
					continue;
				}
				const float FreeM = RayFreeDistanceM(Job, Data, LockBounds, Job.Chest, Offset, ReachM);
				if (FreeM >= DepthM)
				{
					++Clears;
				}
			}
		}
		return Total > 0 ? static_cast<float>(Clears) / static_cast<float>(Total) : 0.0f;
	}

	FVoxelIntBox MakeLockBounds(const FAstrosolShelterJob& Job)
	{
		const FVector ChestVoxel = WorldToVoxel(Job, Job.Chest);
		const float PerM = 1.0f / FMath::Max(MetersPerVoxel(Job), 0.01f);
		const float DepthM = DepthBelowSurfaceM(Job, Job.Chest);
		// Dug shafts and pits count along the whole walk, so below the surface the
		// lock reaches as far as the walks go. A read lock costs the same at any size.
		const float ReachM = DepthM > 0.0f ? static_cast<float>(MaxLampWalkSamples) : Job.Settings.OcclusionM;
		const float HorizM = FMath::Max3(FMath::Max(ReachM, Job.Settings.OcclusionM), Job.Settings.PitWallReachM, Job.Settings.NearbyReachM + 2.0f) + 6.0f;
		const float HorizV = HorizM * PerM;
		const float DownV = (Job.Settings.NearbyReachM + 4.0f) * PerM;
		const float UpV = FMath::Max(Job.Settings.CoverBlendM + 8.0f, FMath::Min(DepthM, static_cast<float>(MaxCoverWalkSamples)) + 12.0f) * PerM;
		const int32 MinX = FMath::FloorToInt32(ChestVoxel.X - HorizV);
		const int32 MinY = FMath::FloorToInt32(ChestVoxel.Y - HorizV);
		const int32 MinZ = FMath::FloorToInt32(ChestVoxel.Z - DownV);
		const int32 MaxX = FMath::CeilToInt32(ChestVoxel.X + HorizV);
		const int32 MaxY = FMath::CeilToInt32(ChestVoxel.Y + HorizV);
		const int32 MaxZ = FMath::CeilToInt32(ChestVoxel.Z + UpV);
		return FVoxelIntBox(FIntVector(MinX, MinY, MinZ), FIntVector(MaxX, MaxY, MaxZ));
	}

	void RunJob(FAstrosolShelterJob& Job)
	{
		if (!Job.VoxelData.IsValid() || !Job.Generator)
		{
			Job.bFailed = true;
			Job.bDone = true;
			return;
		}

		FVoxelData& Data = *Job.VoxelData;
		const FVoxelIntBox Wanted = MakeLockBounds(Job);
		if (!Wanted.Intersect(Data.WorldBounds))
		{
			Job.bFailed = true;
			Job.bDone = true;
			return;
		}
		const FVoxelIntBox LockBounds = Wanted.Overlap(Data.WorldBounds);
		if (!LockBounds.IsValid())
		{
			Job.bFailed = true;
			Job.bDone = true;
			return;
		}

		FVoxelReadScopeLock Lock(Data, LockBounds, TEXT("AstrosolShelter"));
		if (Job.bCancel.load(std::memory_order_relaxed))
		{
			Job.bDone = true;
			return;
		}

		const float DepthM = DepthBelowSurfaceM(Job, Job.Chest);
		const int32 CoverLimit = FMath::Max(1, FMath::CeilToInt32(FMath::Max(Job.Settings.CoverBlendM, 1.0f)));
		const int32 Overhead = CoverThickness(Job, Data, LockBounds, Job.Chest, FVector::UpVector, CoverLimit);
		int32 Hits = 0;
		if (Overhead > 0)
		{
			Hits = 1;
			for (int32 Index = 1; Index < FanCount; ++Index)
			{
				if (CoverThickness(Job, Data, LockBounds, Job.Chest, FanDirection(Index), CoverLimit) > 0)
				{
					++Hits;
				}
			}
		}

		int32 OpenRays = 0;
		for (int32 Index = 0; Index < RingCount; ++Index)
		{
			if (HorizontalRayClear(Job, Data, LockBounds, Job.Chest, RingDirection(Index), RingReachM))
			{
				++OpenRays;
			}
		}

		const float SkyCover = static_cast<float>(Hits) / static_cast<float>(FanCount);
		const float Openness = static_cast<float>(OpenRays) / static_cast<float>(RingCount);
		const float CoverM = static_cast<float>(Overhead) * MetersPerVoxel(Job);
		const float Roof = RoofBlend(CoverM, SkyCover, Openness, Job.Settings.CoverBlendM);
		float PitWidth = Job.Settings.PitWallReachM;
		if (DepthM > 0.0f && Roof < 1.0f)
		{
			PitWidth = MeasurePitWidth(Job, Data, LockBounds);
		}
		float Aperture = 1.0f;
		if (DepthM > 0.5f && EnclosureTightness(Openness, Job.Settings) > 0.0f)
		{
			Aperture = MeasureSkyAperture(Job, Data, LockBounds, DepthM);
		}
		const float Shaft = ShaftBlend(DepthM, Openness, Aperture, Job.Settings);
		const float Pit = PitBlend(DepthM, PitWidth, Job.Settings);

		Job.Result.SunVisibility = MeasureVisibility(Job, Data, LockBounds, Job.SunDir, Job.SunLamp, Job.SunCollision);
		Job.Result.GiantVisibility = MeasureVisibility(Job, Data, LockBounds, Job.GiantDir, Job.GiantLamp, Job.GiantCollision);
		Job.Result.Shelter = FMath::Clamp(FMath::Max3(Roof, Shaft, Pit), 0.0f, 1.0f);
		Job.Result.DepthM = DepthM;
		Job.Result.UndergroundC = UndergroundTempC(Job.Settings, DepthM);
		Job.Result.bReady = true;
		Job.bDone = true;
	}

	void FillCollision(
		UWorld* World,
		AActor* Owner,
		const FVector& Chest,
		const FVector& LampDir,
		float LampFraction,
		float CollisionCm,
		float NearbyReachCm,
		AstrosolShelter::FLampCollision& Out)
	{
		Out = AstrosolShelter::FLampCollision();
		if (LampFraction <= 0.0f || LampDir.SizeSquared() < 0.000001f)
		{
			return;
		}
		Out.bChestBlocked = CollisionRayBlocked(World, Chest, LampDir, CollisionCm, Owner);
		// Nearby leftovers still need boulder and pod hits when the chest was
		// blocked by voxels or a distant rim, not only by a collision hit.
		for (int32 Index = 0; Index < RingCount; ++Index)
		{
			const FVector Point = Chest + RingDirection(Index) * NearbyReachCm;
			Out.bNearbyBlocked[Index] = CollisionRayBlocked(World, Point, LampDir, CollisionCm, Owner);
		}
	}
}

FAstrosolShelter::FAstrosolShelter() = default;

FAstrosolShelter::~FAstrosolShelter()
{
	Stop();
}

void FAstrosolShelter::Start(UWorld* World, AActor* Owner)
{
	Stop();
	State = MakeShared<FState, ESPMode::ThreadSafe>();
	State->World = World;
	State->Owner = Owner;
	State->Settings = AstrosolShelter::ReadSettings();
	Sample = FAstrosolShelterSample();
	Sample.UndergroundC = State->Settings.UndergroundFallbackC;
}

void FAstrosolShelter::Stop()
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
	State.Reset();
}

void FAstrosolShelter::UpdateFromSurvivalTimer()
{
	using namespace AstrosolShelter;
	if (!State || State->bShutdown)
	{
		return;
	}

	State->SecondsSinceSample += 0.25f;

	if (State->Job && State->Job->bDone.load())
	{
		TSharedPtr<FAstrosolShelterJob, ESPMode::ThreadSafe> Done = MoveTemp(State->Job);
		State->Job.Reset();
		Done->Task = UE::Tasks::FTask();
		if (!Done->bCancel.load() && !Done->bFailed && Done->Result.bReady)
		{
			Sample = Done->Result;
		}
		else if (Done->bFailed && !State->bLoggedVoxel)
		{
			State->bLoggedVoxel = true;
			AstrosolLogFailure(
				TEXT("AstrosolShelter sample"),
				TEXT("FAstrosolShelter::UpdateFromSurvivalTimer"),
				TEXT("Shelter voxel walk failed, so the previous shade reading stays"));
		}
	}

	UWorld* World = State->World.Get();
	AActor* Owner = State->Owner.Get();
	if (!World || !Owner)
	{
		return;
	}

	AAstrosolSkyRig* Sky = FindSky(World);
	if (!Sky)
	{
		if (!State->bLoggedSky)
		{
			State->bLoggedSky = true;
			AstrosolLogFailure(
				TEXT("AstrosolShelter sky"),
				TEXT("FAstrosolShelter::UpdateFromSurvivalTimer"),
				TEXT("No sky rig was found for shade"));
		}
		return;
	}

	if (!State->VoxelWorld.IsValid())
	{
		State->VoxelWorld = FindVoxelWorld(World);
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
			if (!State->bLoggedGenerator)
			{
				State->bLoggedGenerator = true;
				AstrosolLogFailure(
					TEXT("AstrosolShelter generator"),
					TEXT("FAstrosolShelter::UpdateFromSurvivalTimer"),
					TEXT("Voxel world does not use UAstrosolMoonGenerator, so shade stays open"));
			}
			return;
		}
		State->Generator = StaticCastSharedRef<FAstrosolMoonGeneratorInstance>(Instance);
	}

	const FVector Chest = ChestWorld(Owner);
	const FVector SunDir = AstrosolShelter::ClampLampAim(Sky->GetSunDirection());
	const FVector GiantDir = AstrosolShelter::ClampLampAim(Sky->GetGiantDirection());
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(State->Settings.LightDirDeg));
	const bool bMoved = !State->bHaveSamplePose || FVector::DistSquared(Chest, State->LastChest) >= FMath::Square(State->Settings.RefreshMoveM * 100.0f);
	const bool bLightMoved = !State->bHaveSamplePose
		|| FVector::DotProduct(SunDir, State->LastSunDir) < MinDot
		|| FVector::DotProduct(GiantDir, State->LastGiantDir) < MinDot;
	const bool bDue = State->SecondsSinceSample >= State->Settings.RefreshSeconds;
	if (State->Job || (!bMoved && !bLightMoved && !bDue && Sample.bReady))
	{
		return;
	}

	TSharedRef<FAstrosolShelterJob, ESPMode::ThreadSafe> NewJob = MakeShared<FAstrosolShelterJob, ESPMode::ThreadSafe>();
	NewJob->Settings = State->Settings;
	NewJob->Chest = Chest;
	NewJob->SunDir = SunDir;
	NewJob->GiantDir = GiantDir;
	NewJob->SunLamp = Sky->GetSunLampFraction();
	NewJob->GiantLamp = Sky->GetGiantLampFraction();
	FillCollision(World, Owner, Chest, SunDir, NewJob->SunLamp, State->Settings.CollisionM * 100.0f, State->Settings.NearbyReachM * 100.0f, NewJob->SunCollision);
	FillCollision(World, Owner, Chest, GiantDir, NewJob->GiantLamp, State->Settings.CollisionM * 100.0f, State->Settings.NearbyReachM * 100.0f, NewJob->GiantCollision);
	NewJob->VoxelData = VoxelWorld->GetDataSharedPtr();
	NewJob->Generator = State->Generator;
	if (UAstrosolTerrainShadowComponent* Shadow = Sky->GetTerrainShadow())
	{
		NewJob->Heights = Shadow->GetHeights();
	}
	NewJob->VoxelToWorld = VoxelWorld->GetTransform();
	NewJob->WorldOffset = FVector(VoxelWorld->GetWorldOffset());
	NewJob->VoxelSize = FMath::Max(static_cast<double>(VoxelWorld->VoxelSize), 1.0);
	NewJob->Task = UE::Tasks::Launch(TEXT("AstrosolShelter"), [NewJob]()
	{
		AstrosolShelter::RunJob(*NewJob);
	}, UE::Tasks::ETaskPriority::BackgroundNormal);

	State->Job = NewJob;
	State->LastChest = Chest;
	State->LastSunDir = SunDir;
	State->LastGiantDir = GiantDir;
	State->SecondsSinceSample = 0.0f;
	State->bHaveSamplePose = true;

	if (!Sample.bReady && State->Generator)
	{
		const FVector Voxel = VoxelWorld->GlobalToLocalFloat(Chest).ToFloat();
		const float Surface = State->Generator->SampleHeightUncached(Voxel.X, Voxel.Y);
		const float DepthM = FMath::Max(0.0f, (Surface - static_cast<float>(Voxel.Z)) * static_cast<float>(VoxelWorld->VoxelSize) * 0.01f);
		if (DepthM > 2.0f)
		{
			Sample.SunVisibility = 0.0f;
			Sample.GiantVisibility = 0.0f;
			Sample.Shelter = 1.0f;
			Sample.DepthM = DepthM;
			Sample.UndergroundC = UndergroundTempC(State->Settings, DepthM);
		}
	}
}
