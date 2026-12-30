#include "AstrosolTerrainShadow.h"

#include "Async/ParallelFor.h"
#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolWorldLayout.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RHITypes.h"
#include "Tasks/Task.h"
#include "VoxelData/VoxelData.h"
#include "VoxelWorld.h"

#include <atomic>

struct FAstrosolTerrainShadowJob
{
	struct FLight
	{
		FVector Toward = FVector::UpVector;
		bool bBuild = false;
		TArray<float> Packed;
	};

	UE::Tasks::FTask Task;
	std::atomic<bool> bCancel{ false };
	bool bBadHeight = false;

	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> Previous;
	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> Heights;
	FTransform VoxelToWorld;
	FVector WorldOffset = FVector::ZeroVector;
	double VoxelSize = 100.0;

	int32 Size = 512;
	float TexelCm = 200.0f;
	FVector Origin = FVector::ZeroVector;
	float SkipCm = 800.0f;
	float DugReachCm = 1000.0f;
	float BiasCm = 75.0f;
	FLight Lights[2];
};

namespace AstrosolTerrainShadow
{
	const TCHAR* MaterialPath = TEXT("/Game/Astrosol/Sky/Materials/M_TerrainShadow.M_TerrainShadow");
	constexpr float FadeDistanceCm = 100000000.0f;
	constexpr int32 TileSize = 16;

	void BuildHeights(FAstrosolTerrainShadowJob& Job)
	{
		TSharedRef<FAstrosolTerrainHeights, ESPMode::ThreadSafe> Map = MakeShared<FAstrosolTerrainHeights, ESPMode::ThreadSafe>();
		const int32 Size = Job.Size;
		Map->Size = Size;
		Map->TexelCm = Job.TexelCm;
		Map->Origin = Job.Origin;
		Map->Values.SetNumZeroed(Size * Size);

		const FAstrosolTerrainHeights* Old = Job.Previous.Get();
		int32 ShiftX = 0;
		int32 ShiftY = 0;
		float ShiftZ = 0.0f;
		if (Old)
		{
			ShiftX = FMath::RoundToInt32((Map->Origin.X - Old->Origin.X) / Map->TexelCm);
			ShiftY = FMath::RoundToInt32((Map->Origin.Y - Old->Origin.Y) / Map->TexelCm);
			ShiftZ = static_cast<float>(Old->Origin.Z - Map->Origin.Z);
		}

		const double StepVoxels = Map->TexelCm / Job.VoxelSize;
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

			const bool bReuse = Old && X0 + ShiftX >= 0 && Y0 + ShiftY >= 0
				&& X0 + ShiftX + CountX <= Size && Y0 + ShiftY + CountY <= Size;
			if (bReuse)
			{
				for (int32 Y = 0; Y < CountY; ++Y)
				{
					for (int32 X = 0; X < CountX; ++X)
					{
						Map->Values[(Y0 + Y) * Size + X0 + X] = Old->Values[(Y0 + Y + ShiftY) * Size + X0 + X + ShiftX] + ShiftZ;
					}
				}
				return;
			}

			const FVector First = Map->Origin + FVector((X0 + 0.5) * Map->TexelCm, (Y0 + 0.5) * Map->TexelCm, 0.0);
			const FVector Local = Job.VoxelToWorld.InverseTransformPosition(First) / Job.VoxelSize - Job.WorldOffset;
			float Grid[TileSize * TileSize];
			Job.Generator->SampleHeightGridUncached(Local.X, Local.Y, StepVoxels, CountX, CountY, Grid);
			if (const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Job.Generator->GetWorldLayout())
			{
				if (const IAstrosolCaveOpenings* Openings = Layout->GetCaveOpenings())
				{
					Openings->LowerHeights(Local.X, Local.Y, StepVoxels, CountX, CountY, static_cast<float>(StepVoxels), Grid);
				}
			}
			for (int32 Y = 0; Y < CountY; ++Y)
			{
				for (int32 X = 0; X < CountX; ++X)
				{
					const FVector Surface(Local.X + X * StepVoxels, Local.Y + Y * StepVoxels, Grid[Y * CountX + X]);
					const double WorldZ = Job.VoxelToWorld.TransformPosition((Surface + Job.WorldOffset) * Job.VoxelSize).Z;
					Map->Values[(Y0 + Y) * Size + X0 + X] = static_cast<float>(WorldZ - Map->Origin.Z);
				}
			}
		}, EParallelForFlags::BackgroundPriority);

		Map->MaxHeight = -UE_BIG_NUMBER;
		for (float& Value : Map->Values)
		{
			if (!FMath::IsFinite(Value))
			{
				Job.bBadHeight = true;
				Value = 0.0f;
			}
			Map->MaxHeight = FMath::Max(Map->MaxHeight, Value);
		}
		Job.Heights = Map;
	}

	/**
	 * Packs (ground height, blocking height) per texel. Light is blocked below the blocking height.
	 * Walks the grid one line at a time away from the light, carrying the highest shadowing ground.
	 */
	void BuildShadow(const FAstrosolTerrainShadowJob& Job, const FVector& Toward, TArray<float>& OutPacked)
	{
		const FAstrosolTerrainHeights& Map = *Job.Heights;
		const int32 Size = Map.Size;
		OutPacked.SetNumUninitialized(Size * Size * 2);

		const FVector Light = Toward.GetSafeNormal();
		const float SinElev = FMath::Clamp(static_cast<float>(Light.Z), 0.0f, 1.0f);
		const float Horiz = static_cast<float>(FVector2D(Light.X, Light.Y).Size());

		// Depth at which a dug hole stops receiving light. The shader adds the surface tolerance on top.
		const float RoofDepth = Job.DugReachCm * SinElev;

		for (int32 Index = 0; Index < Size * Size; ++Index)
		{
			const float Ground = Map.Values[Index];
			OutPacked[Index * 2] = Ground;
			OutPacked[Index * 2 + 1] = Ground - RoofDepth;
		}
		if (Horiz < 0.001f)
		{
			return;
		}

		const bool bMajorX = FMath::Abs(Light.X) >= FMath::Abs(Light.Y);
		const float Major = static_cast<float>(bMajorX ? Light.X : Light.Y);
		const float Minor = static_cast<float>(bMajorX ? Light.Y : Light.X);
		const float Shift = Minor / FMath::Abs(Major);
		const float StepCm = Map.TexelCm * FMath::Sqrt(1.0f + Shift * Shift);
		const float Drop = StepCm * SinElev / Horiz;
		const int32 SkipSteps = FMath::Clamp(FMath::RoundToInt32(Job.SkipCm / StepCm), 1, Size);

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
				float Carry = Map.Values[Index];
				float Upstream = 0.0f;
				if (SampleLine(Line - 1, Cell + Shift, Upstream))
				{
					Carry = FMath::Max(Carry, Upstream - Drop);
				}
				Horizon[Line * Size + Cell] = Carry;

				if (SampleLine(Line - SkipSteps, Cell + Shift * SkipSteps, Upstream))
				{
					float& Block = OutPacked[Index * 2 + 1];
					Block = FMath::Max(Block, Upstream - Drop * SkipSteps - Job.BiasCm);
				}
			}
		}
	}

	void RunJob(FAstrosolTerrainShadowJob& Job)
	{
		if (!Job.Heights)
		{
			BuildHeights(Job);
		}
		for (FAstrosolTerrainShadowJob::FLight& Light : Job.Lights)
		{
			if (Light.bBuild && !Job.bCancel.load())
			{
				BuildShadow(Job, Light.Toward, Light.Packed);
			}
		}
	}
}

UAstrosolTerrainShadowComponent::UAstrosolTerrainShadowComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAstrosolTerrainShadowComponent::BeginPlay()
{
	Super::BeginPlay();

	auto Meters = [](const TCHAR* Key, float Fallback, float Min)
	{
		return FMath::Max(AstrosolGameConfig::GetFloat(Key, Fallback), Min) * 100.0f;
	};
	MapSize = FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("terrain_shadow_map_size"), 512), 64, 2048);
	TexelCm = Meters(TEXT("terrain_shadow_texel_m"), 2.0f, 0.5f);
	RebuildMoveCm = FMath::Min(Meters(TEXT("terrain_shadow_rebuild_move_m"), 128.0f, 8.0f), 0.25f * MapSize * TexelCm);
	SkipCm = Meters(TEXT("terrain_shadow_skip_m"), 8.0f, 0.0f);
	DugReachCm = Meters(TEXT("terrain_shadow_dug_reach_m"), 10.0f, 0.0f);
	ToleranceCm = Meters(TEXT("terrain_shadow_surface_tolerance_m"), 2.0f, 0.0f);
	SoftEdgeCm = Meters(TEXT("terrain_shadow_soft_edge_m"), 1.0f, 0.05f);
	BiasCm = Meters(TEXT("terrain_shadow_bias_m"), 0.75f, 0.0f);
	RaySkipCm = Meters(TEXT("terrain_shadow_ray_skip_m"), 36.0f, 0.0f);
	const float DirDeg = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("terrain_shadow_light_dir_deg"), 0.2f), 0.01f);
	MinDirectionDot = FMath::Cos(FMath::DegreesToRadians(static_cast<double>(DirDeg)));
	JobPeriod = 1.0f / FMath::Max(AstrosolGameConfig::GetFloat(TEXT("terrain_shadow_sweep_max_hz"), 4.0f), 0.25f);

	ShadowTextures.SetNum(2);
	ShadowInstances.SetNum(2);
	ShadowMaterial = LoadObject<UMaterialInterface>(nullptr, AstrosolTerrainShadow::MaterialPath);
	if (!ShadowMaterial)
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainShadow material"),
			TEXT("UAstrosolTerrainShadowComponent::BeginPlay"),
			TEXT("M_TerrainShadow failed to load, so terrain will not block sky light beyond ordinary shadows"));
	}
}

void UAstrosolTerrainShadowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Job)
	{
		Job->bCancel = true;
		Job->Task.Wait();
		Job.Reset();
	}
	Heights.Reset();
	Generator.Reset();
	Super::EndPlay(EndPlayReason);
}

bool UAstrosolTerrainShadowComponent::BindGenerator()
{
	if (Generator)
	{
		return true;
	}
	if (!VoxelWorld.IsValid())
	{
		for (TActorIterator<AVoxelWorld> It(GetWorld()); It; ++It)
		{
			VoxelWorld = *It;
			break;
		}
	}
	AVoxelWorld* World = VoxelWorld.Get();
	if (!World || !World->IsCreated())
	{
		return false;
	}

	const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = World->GetData().Generator;
	if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
	{
		bDisabled = true;
		AstrosolLogFailure(
			TEXT("AstrosolTerrainShadow generator"),
			TEXT("UAstrosolTerrainShadowComponent::BindGenerator"),
			TEXT("Voxel world does not use UAstrosolMoonGenerator, so terrain shadows are off"));
		return false;
	}
	Generator = StaticCastSharedRef<FAstrosolMoonGeneratorInstance>(Instance);
	return true;
}

void UAstrosolTerrainShadowComponent::UpdateShadow(const FVector& CameraLocation, float DeltaSeconds)
{
	if (bDisabled || !HasBegunPlay() || !BindGenerator())
	{
		return;
	}

	SecondsSinceJob += DeltaSeconds;
	if (Job)
	{
		if (!Job->Task.IsCompleted())
		{
			return;
		}
		FinishJob();
	}

	const bool bRebuild = !Heights || FVector::DistSquared2D(CameraLocation, Heights->Center()) >= FMath::Square(RebuildMoveCm);
	if (bRebuild)
	{
		StartJob(CameraLocation, true);
		return;
	}
	if (SecondsSinceJob < JobPeriod)
	{
		return;
	}
	for (const FLightState& Light : Lights)
	{
		if (Light.bOn && (!Light.bBuilt || FVector::DotProduct(Light.Toward, Light.BuiltToward) < MinDirectionDot))
		{
			StartJob(CameraLocation, false);
			return;
		}
	}
}

void UAstrosolTerrainShadowComponent::StartJob(const FVector& CameraLocation, bool bRebuildHeights)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!World)
	{
		return;
	}

	TSharedRef<FAstrosolTerrainShadowJob, ESPMode::ThreadSafe> NewJob = MakeShared<FAstrosolTerrainShadowJob, ESPMode::ThreadSafe>();
	NewJob->Size = MapSize;
	NewJob->TexelCm = TexelCm;
	NewJob->SkipCm = SkipCm;
	NewJob->DugReachCm = DugReachCm;
	NewJob->BiasCm = BiasCm;
	if (bRebuildHeights)
	{
		const double Tile = static_cast<double>(TexelCm) * AstrosolTerrainShadow::TileSize;
		const double Half = 0.5 * MapSize * TexelCm;
		NewJob->Origin = FVector(
			FMath::GridSnap(CameraLocation.X, Tile) - Half,
			FMath::GridSnap(CameraLocation.Y, Tile) - Half,
			FMath::GridSnap(CameraLocation.Z, 10000.0));
		NewJob->Generator = Generator;
		NewJob->Previous = Heights;
		NewJob->VoxelToWorld = World->GetTransform();
		NewJob->WorldOffset = FVector(World->GetWorldOffset());
		NewJob->VoxelSize = FMath::Max(static_cast<double>(World->VoxelSize), 1.0);
	}
	else
	{
		NewJob->Heights = Heights;
	}

	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FLightState& Light = Lights[Index];
		NewJob->Lights[Index].Toward = Light.Toward;
		// A light that already carries the material is refreshed with the map even while it is off.
		NewJob->Lights[Index].bBuild = ShadowMaterial && (bRebuildHeights
			? (Light.bOn || Light.bBuilt)
			: (Light.bOn && (!Light.bBuilt || FVector::DotProduct(Light.Toward, Light.BuiltToward) < MinDirectionDot)));
	}

	NewJob->Task = UE::Tasks::Launch(TEXT("AstrosolTerrainShadow"), [NewJob]()
	{
		AstrosolTerrainShadow::RunJob(*NewJob);
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
	Job = NewJob;
	SecondsSinceJob = 0.0f;
}

void UAstrosolTerrainShadowComponent::FinishJob()
{
	TSharedPtr<FAstrosolTerrainShadowJob, ESPMode::ThreadSafe> Done = MoveTemp(Job);
	Job.Reset();
	Done->Task = UE::Tasks::FTask();

	if (Done->bBadHeight)
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainShadow heights"),
			TEXT("UAstrosolTerrainShadowComponent::FinishJob"),
			TEXT("Generator returned a height that is not finite, so some terrain shadows may be wrong"));
	}

	const bool bNewMap = Heights != Done->Heights;
	Heights = Done->Heights;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FLightState& Light = Lights[Index];
		if (bNewMap)
		{
			Light.bBuilt = false;
		}
		if (Done->Lights[Index].bBuild && UploadLight(Index, MoveTemp(Done->Lights[Index].Packed)))
		{
			Light.bBuilt = true;
			Light.BuiltToward = Done->Lights[Index].Toward;
		}
	}
}

bool UAstrosolTerrainShadowComponent::UploadLight(int32 Index, TArray<float>&& Packed)
{
	if (Packed.Num() != MapSize * MapSize * 2)
	{
		AstrosolLogFailure(
			TEXT("AstrosolTerrainShadow upload"),
			TEXT("UAstrosolTerrainShadowComponent::UploadLight"),
			TEXT("Shadow map has the wrong size and was dropped"));
		return false;
	}

	if (!ShadowInstances[Index])
	{
		ShadowInstances[Index] = UMaterialInstanceDynamic::Create(ShadowMaterial, this);
	}
	UMaterialInstanceDynamic* Instance = ShadowInstances[Index];

	if (!ShadowTextures[Index])
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(MapSize, MapSize, PF_G32R32F);
		if (Texture)
		{
			Texture->SRGB = false;
			Texture->Filter = TF_Bilinear;
			Texture->AddressX = TA_Clamp;
			Texture->AddressY = TA_Clamp;
			Texture->NeverStream = true;
			Texture->UpdateResource();
			ShadowTextures[Index] = Texture;
		}
	}
	if (ShadowTextures[Index])
	{
		TArray<float>* Data = new TArray<float>(MoveTemp(Packed));
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, MapSize, MapSize);
		ShadowTextures[Index]->UpdateTextureRegions(
			0, 1, Region, MapSize * 2 * sizeof(float), 2 * sizeof(float),
			reinterpret_cast<uint8*>(Data->GetData()),
			[Data](uint8*, const FUpdateTextureRegion2D* Regions)
			{
				delete Data;
				delete Regions;
			});
	}

	if (!Instance || !ShadowTextures[Index])
	{
		ShadowMaterial = nullptr;
		AstrosolLogFailure(
			TEXT("AstrosolTerrainShadow upload"),
			TEXT("UAstrosolTerrainShadowComponent::UploadLight"),
			TEXT("Could not create the shadow texture or material, so terrain shadows are off"));
		return false;
	}

	Instance->SetTextureParameterValue(TEXT("ShadowMap"), ShadowTextures[Index]);
	Instance->SetVectorParameterValue(TEXT("MapOrigin"), FLinearColor(Heights->Origin));
	Instance->SetVectorParameterValue(TEXT("MapParams"), FLinearColor(MapSize * TexelCm, SoftEdgeCm, ToleranceCm, 1.0f));
	return true;
}

void UAstrosolTerrainShadowComponent::DriveLight(EAstrosolSkyLight Which, UDirectionalLightComponent* Light, const FVector& TowardLight)
{
	if (!Light || ShadowInstances.Num() < 2)
	{
		return;
	}
	const int32 Index = static_cast<int32>(Which);
	FLightState& State = Lights[Index];
	State.Toward = TowardLight;
	State.bOn = ShadowMaterial && Light->IsVisible();

	UMaterialInstanceDynamic* Instance = ShadowInstances[Index];
	if (State.bBuilt && Instance && Light->LightFunctionMaterial != Instance)
	{
		Light->SetLightFunctionFadeDistance(AstrosolTerrainShadow::FadeDistanceCm);
		Light->SetLightFunctionDisabledBrightness(1.0f);
		Light->SetLightFunctionMaterial(Instance);
	}
}

bool UAstrosolTerrainShadowComponent::IsReady() const
{
	return Heights.IsValid();
}

bool UAstrosolTerrainShadowComponent::IsRayBlocked(const FVector& Origin, const FVector& Direction) const
{
	if (!Heights)
	{
		return false;
	}
	const FAstrosolTerrainHeights& Map = *Heights;
	const FVector3f Start = Map.ToGrid(Origin);
	if (!Map.Contains(Start.X, Start.Y))
	{
		return false;
	}
	const FVector3f Dir(Direction.GetSafeNormal());
	if (Dir.Z >= 0.0f && Start.Z > Map.MaxHeight)
	{
		return false;
	}

	// In a dug tunnel, collision may not reach the rock overhead, so start checking sooner.
	const bool bUnderground = Start.Z < Map.Sample(Start.X, Start.Y) - ToleranceCm;
	const float First = bUnderground ? DugReachCm + ToleranceCm : RaySkipCm;
	const float Horiz = FMath::Max(FMath::Sqrt(Dir.X * Dir.X + Dir.Y * Dir.Y), 0.05f);
	const float Step = Map.TexelCm / Horiz;
	const FVector3f GridDir(Dir.X / Map.TexelCm, Dir.Y / Map.TexelCm, Dir.Z);

	for (float Travel = First; ; Travel += Step)
	{
		const FVector3f Point = Start + GridDir * Travel;
		if (Dir.Z >= 0.0f && Point.Z > Map.MaxHeight)
		{
			return false;
		}
		if (!Map.Contains(Point.X, Point.Y))
		{
			// A ray still heading down past the map ends in the ground.
			return Dir.Z < 0.0f;
		}
		if (Point.Z < Map.Sample(Point.X, Point.Y))
		{
			return true;
		}
	}
}
