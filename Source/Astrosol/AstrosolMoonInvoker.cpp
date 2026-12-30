#include "AstrosolMoonInvoker.h"

#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolWorldLayout.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Tasks/Task.h"
#include "TimerManager.h"
#include "VoxelData/VoxelData.h"
#include "VoxelDefinitions.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelWorld.h"
#include "VoxelWorldInterface.h"

namespace AstrosolMoonInvoker
{
	int32 FloorDiv(int32 A, int32 B)
	{
		const int32 Used = FMath::Max(B, 1);
		const int32 Quot = A / Used;
		const int32 Rem = A % Used;
		return (Rem != 0 && ((Rem < 0) != (Used < 0))) ? Quot - 1 : Quot;
	}

	int32 ChunkSizeVoxels()
	{
		return RENDER_CHUNK_SIZE;
	}
}

void UAstrosolMoonInvokerComponent::ApplyConfig()
{
	LodRangeCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_lod_range_m"), 150.0f), 8.0f) * 100.0f;
	SpawnRangeCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_spawn_range_m"), 24.0f), 8.0f) * 100.0f;
	CollisionRangeCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_collision_range_m"), 40.0f), 4.0f) * 100.0f;
	SurfaceLoadDepthCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_surface_load_depth_m"), 64.0f), 8.0f) * 100.0f;
	NearLoadRangeCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_near_load_range_m"), 32.0f), 4.0f) * 100.0f;
	NearLoadDepthCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_near_load_depth_m"), 32.0f), 8.0f) * 100.0f;
	UndergroundLoadRangeCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_underground_load_range_m"), 48.0f), 8.0f) * 100.0f;
	if (IsPrimarySurfaceInvoker())
	{
		StartSurfaceStreamTimer();
	}
}

void UAstrosolMoonInvokerComponent::RefreshInvoker()
{
	if (!IsInvokerEnabled())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker refresh"),
			TEXT("UAstrosolMoonInvokerComponent::RefreshInvoker"),
			TEXT("Invoker was disabled, so LOD and collision bounds could not refresh"));
		return;
	}

	if (IsPrimarySurfaceInvoker())
	{
		UpdateSurfaceColumns();
	}

	// PROTECTED FIX: refresh invokers in place. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Disabling and re-enabling the invoker removed the collision under the player.
	// Keep this invoker registered. Disable+Enable drops underfoot collision while
	// the LOD manager rebuilds. RefreshAllVoxelInvokers re-reads bounds in place.
	UVoxelInvokerComponentBase::RefreshAllVoxelInvokers();
}

bool UAstrosolMoonInvokerComponent::IsLocalInvoker_Implementation() const
{
	// PROTECTED FIX: invoker always counts as local. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Without this override the first play load was empty.
	// Play invokers sit on the local character. The plugin default skips LOD when
	// the pawn is not yet locally controlled, which left the first play load empty.
	return true;
}

int32 UAstrosolMoonInvokerComponent::ComputeSpawnFloorZ() const
{
	return FMath::FloorToInt(CachedSpawnSurfaceZ) - AstrosolMoonInvoker::ChunkSizeVoxels();
}

int32 UAstrosolMoonInvokerComponent::ComputeSpawnDownVoxels(const FIntVector& Center, float VoxelSize) const
{
	(void)VoxelSize;
	if (!bHaveSpawnSurface)
	{
		return 1;
	}
	return FMath::Max(Center.Z - ComputeSpawnFloorZ(), 1);
}

float UAstrosolMoonInvokerComponent::GetSpawnTraceDownCm() const
{
	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	const float VoxelSize = FMath::Max(VoxelWorld ? VoxelWorld->VoxelSize : 100.0f, 1.0f);
	FIntVector Center = FIntVector::ZeroValue;
	if (VoxelWorld)
	{
		Center = VoxelWorld->GlobalToLocal(GetComponentLocation());
	}
	if (!bHaveSpawnSurface)
	{
		return FMath::Max(SpawnRangeCm, 800.0f);
	}
	return static_cast<float>(ComputeSpawnDownVoxels(Center, VoxelSize)) * VoxelSize;
}

// PROTECTED FIX: spawn loads the underfoot surface. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Spawn bounds are built around the real sky-facing surface under the player. Do not fall
// back to loading the 2000 m column or a fixed box around the spawn point; that was slow
// or missed crater floors.
void UAstrosolMoonInvokerComponent::CacheSpawnSurfaceIfNeeded(AVoxelWorld* VoxelWorld) const
{
	if (bHaveSpawnSurface || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		return;
	}
	const FAstrosolMoonGeneratorInstance* Generator = GetGeneratorInstance(VoxelWorld);
	if (!Generator)
	{
		return;
	}
	const FIntVector Center = VoxelWorld->GlobalToLocal(GetComponentLocation());
	float Height = 0.0f;
	if (!SampleSkySurfaceZ(*Generator, static_cast<float>(Center.X), static_cast<float>(Center.Y), Height))
	{
		if (!bLoggedSpawnSurfaceCacheFailure)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonInvoker spawn surface"),
				TEXT("UAstrosolMoonInvokerComponent::CacheSpawnSurfaceIfNeeded"),
				TEXT("Sky-facing surface under the play invoker could not be sampled, so spawn load stays unpublished"));
			bLoggedSpawnSurfaceCacheFailure = true;
		}
		return;
	}
	CachedSpawnSurfaceZ = Height;
	bHaveSpawnSurface = true;
	if (!bLoggedSpawnSurfaceCache)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker spawn surface cache"),
			TEXT("UAstrosolMoonInvokerComponent::CacheSpawnSurfaceIfNeeded"),
			FString::Printf(
				TEXT("Cached sky-facing spawn surface height Z=%.2f under invoker voxel (%d, %d, %d); spawn floor Z=%d"),
				CachedSpawnSurfaceZ,
				Center.X,
				Center.Y,
				Center.Z,
				ComputeSpawnFloorZ()));
		bLoggedSpawnSurfaceCache = true;
	}
}

void UAstrosolMoonInvokerComponent::DisableSpawnLoadUntilSurfaceCached(FVoxelInvokerSettings& Settings) const
{
	Settings.bUseForLOD = false;
	Settings.bUseForCollisions = false;
	Settings.bUseForNavmesh = false;
	Settings.LODBounds = FVoxelIntBox(FIntVector::ZeroValue, FIntVector(1, 1, 1));
	Settings.CollisionsBounds = Settings.LODBounds;
	if (!bLoggedSpawnLoadWaitingForSurface)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker spawn load wait"),
			TEXT("UAstrosolMoonInvokerComponent::GetInvokerSettings_Implementation"),
			TEXT("Spawn LOD and collision stay unpublished until the sky-facing surface under the player is cached"));
		bLoggedSpawnLoadWaitingForSurface = true;
	}
}

void UAstrosolMoonInvokerComponent::LogPlaySpawnInvokerIfNeeded(AVoxelWorldInterface* VoxelWorld) const
{
	if (!IsPrimarySurfaceInvoker() || !bSpawnHold || !VoxelWorld)
	{
		return;
	}

	const FIntVector Center = VoxelWorld->GlobalToLocal(GetComponentLocation());
	if (!bLoggedPlayInvokerVoxelPosition)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker play invoker voxel position"),
			TEXT("UAstrosolMoonInvokerComponent::GetInvokerVoxelPosition_Implementation"),
			FString::Printf(
				TEXT("Play invoker voxel position is (%d, %d, %d) at world (%.1f, %.1f, %.1f)"),
				Center.X,
				Center.Y,
				Center.Z,
				GetComponentLocation().X,
				GetComponentLocation().Y,
				GetComponentLocation().Z));
		bLoggedPlayInvokerVoxelPosition = true;
	}
}

// PROTECTED FIX: publish spawn bounds after caching. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// The invoker must be refreshed after the surface height is cached, or the underfoot box
// never loads.
void UAstrosolMoonInvokerComponent::PrepareSpawnLoadAfterWorldCreated()
{
	if (!IsPrimarySurfaceInvoker() || !bSpawnHold)
	{
		return;
	}

	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return;
	}
	CachedVoxelWorld = VoxelWorld;
	CacheSpawnSurfaceIfNeeded(VoxelWorld);
	LogPlaySpawnInvokerIfNeeded(VoxelWorld);

	if (!bHaveSpawnSurface)
	{
		return;
	}

	if (!bPreparedSpawnLoadAfterWorldCreated || !bRefreshedAfterSpawnSurfaceCache)
	{
		bPreparedSpawnLoadAfterWorldCreated = true;
		bRefreshedAfterSpawnSurfaceCache = true;
		RefreshInvoker();
	}
}

void UAstrosolMoonInvokerComponent::BeginPlay()
{
	Super::BeginPlay();
	if (IsPrimarySurfaceInvoker())
	{
		StartSurfaceStreamTimer();
	}
}

void UAstrosolMoonInvokerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSurfaceStreamTimer();
	StopCavePrepare();
	ClearSurfaceColumns();
	Super::EndPlay(EndPlayReason);
}

bool UAstrosolMoonInvokerComponent::IsPrimarySurfaceInvoker() const
{
	return !bNearDeepLoad && !bForceNeighborhood && !bSurfaceColumn;
}

void UAstrosolMoonInvokerComponent::StartSurfaceStreamTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (World->GetTimerManager().IsTimerActive(SurfaceStreamTimer))
	{
		return;
	}
	const float StreamSeconds = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_timer_s"), 0.25f), 0.05f);
	World->GetTimerManager().SetTimer(
		SurfaceStreamTimer,
		this,
		&UAstrosolMoonInvokerComponent::TickSurfaceStream,
		StreamSeconds,
		true);
}

void UAstrosolMoonInvokerComponent::StopSurfaceStreamTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SurfaceStreamTimer);
	}
}

void UAstrosolMoonInvokerComponent::TickSurfaceStream()
{
	if (bSpawnHold)
	{
		PrepareSpawnLoadAfterWorldCreated();
		return;
	}
	UpdateSurfaceColumns();
}

AVoxelWorld* UAstrosolMoonInvokerComponent::FindVoxelWorld() const
{
	if (CachedVoxelWorld.IsValid() && CachedVoxelWorld->IsCreated())
	{
		return CachedVoxelWorld.Get();
	}
	UWorld* World = GetWorld();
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

const FAstrosolMoonGeneratorInstance* UAstrosolMoonInvokerComponent::GetGeneratorInstance(AVoxelWorld* VoxelWorld) const
{
	if (CachedGenerator)
	{
		return CachedGenerator;
	}
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return nullptr;
	}
	// Same instance the rest of the moon code uses: VoxelWorld->GetData().Generator.
	const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = VoxelWorld->GetData().Generator;
	if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
	{
		if (!bLoggedMissingGenerator)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonInvoker surface generator"),
				TEXT("UAstrosolMoonInvokerComponent::GetGeneratorInstance"),
				TEXT("Voxel world does not use UAstrosolMoonGenerator, so sky-facing surface height could not be read"));
			bLoggedMissingGenerator = true;
		}
		return nullptr;
	}
	CachedGenerator = &static_cast<const FAstrosolMoonGeneratorInstance&>(Instance.Get());
	return CachedGenerator;
}

bool UAstrosolMoonInvokerComponent::SampleSkySurfaceZ(
	const FAstrosolMoonGeneratorInstance& Generator,
	float X,
	float Y,
	float& OutHeight) const
{
	const float ColumnDepth = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("column_depth"), 2000));
	const float HillAmplitude = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("hill_amplitude"), 2.5f), 0.0f);
	const float RimMax = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("crater_rim_height_max"), 8.0f), 0.0f);
	const float SurfaceDepthM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_surface_load_depth_m"), 64.0f), 8.0f);
	const float ZHigh = ColumnDepth + HillAmplitude + RimMax + 8.0f;
	const float ZLow = ColumnDepth - SurfaceDepthM - static_cast<float>(AstrosolMoonInvoker::ChunkSizeVoxels());
	// Base terrain height, not a density search. Caves open air below the surface and would
	// make a binary search of GetValue land on a cave floor or fail the Z range checks.
	const float Height = Generator.SampleHeightUncached(X, Y);
	if (!FMath::IsFinite(Height) || Height >= ZHigh || Height <= ZLow)
	{
		return false;
	}
	OutHeight = Height;
	return true;
}

const IAstrosolCaveOpenings* UAstrosolMoonInvokerComponent::GetCaveOpenings(AVoxelWorld* VoxelWorld) const
{
	const FAstrosolMoonGeneratorInstance* Generator = GetGeneratorInstance(VoxelWorld);
	if (!Generator)
	{
		return nullptr;
	}
	const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Generator->GetWorldLayout();
	return Layout.IsValid() ? Layout->GetCaveOpenings() : nullptr;
}

void UAstrosolMoonInvokerComponent::RequestCavePrepare(
	const IAstrosolCaveOpenings& Openings,
	FIntPoint Key,
	double MinX,
	double MinY,
	double MaxX,
	double MaxY)
{
	(void)Openings;
	// One job at a time covers the whole streamed area, so columns do not build the same cells twice.
	if (CavePrepareJobs.Num() > 0 || CavePrepareKeys.Contains(Key))
	{
		return;
	}
	if (!CavePrepareState.IsValid())
	{
		CavePrepareState = MakeShared<FAstrosolCavePrepareState, ESPMode::ThreadSafe>();
	}
	if (CavePrepareState->bCancel.load())
	{
		return;
	}

	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	const FAstrosolMoonGeneratorInstance* Generator = GetGeneratorInstance(VoxelWorld);
	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Generator ? Generator->GetWorldLayout() : nullptr;
	if (!Layout.IsValid())
	{
		if (!bLoggedMissingCaveLayout)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonInvoker cave prepare"),
				TEXT("UAstrosolMoonInvokerComponent::RequestCavePrepare"),
				TEXT("World layout was missing, so cave openings could not be prepared for a surface column"));
			bLoggedMissingCaveLayout = true;
		}
		return;
	}

	TSharedRef<FAstrosolCavePrepareJob, ESPMode::ThreadSafe> Job = MakeShared<FAstrosolCavePrepareJob, ESPMode::ThreadSafe>();
	Job->Layout = Layout;
	Job->State = CavePrepareState;
	const double Grow = 2.0 * LodRangeCm / FMath::Max(VoxelWorld->VoxelSize, 1.0f);
	Job->MinX = MinX - Grow;
	Job->MinY = MinY - Grow;
	Job->MaxX = MaxX + Grow;
	Job->MaxY = MaxY + Grow;
	Job->Key = Key;
	Job->Task = UE::Tasks::Launch(TEXT("AstrosolCavePrepare"), [Job]()
	{
		if (!Job->State.IsValid() || Job->State->bCancel.load() || !Job->Layout.IsValid())
		{
			return;
		}
		if (const IAstrosolCaveOpenings* Openings = Job->Layout->GetCaveOpenings())
		{
			Openings->PrepareOpenings(Job->MinX, Job->MinY, Job->MaxX, Job->MaxY);
		}
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
	CavePrepareJobs.Add(Job);
	CavePrepareKeys.Add(Key);
}

void UAstrosolMoonInvokerComponent::StopCavePrepare()
{
	if (CavePrepareState.IsValid())
	{
		CavePrepareState->bCancel = true;
	}
	for (TSharedPtr<FAstrosolCavePrepareJob, ESPMode::ThreadSafe>& Job : CavePrepareJobs)
	{
		if (Job.IsValid())
		{
			Job->Task.Wait();
		}
	}
	CavePrepareJobs.Reset();
	CavePrepareKeys.Reset();
	CavePrepareState.Reset();
}

void UAstrosolMoonInvokerComponent::PruneCavePrepare()
{
	for (int32 Index = CavePrepareJobs.Num() - 1; Index >= 0; --Index)
	{
		TSharedPtr<FAstrosolCavePrepareJob, ESPMode::ThreadSafe>& Job = CavePrepareJobs[Index];
		if (!Job.IsValid() || Job->Task.IsCompleted())
		{
			if (Job.IsValid())
			{
				CavePrepareKeys.Remove(Job->Key);
			}
			CavePrepareJobs.RemoveAt(Index);
		}
	}
}

UAstrosolMoonInvokerComponent* UAstrosolMoonInvokerComponent::FindOrAddColumnInvoker(int32 ChunkX, int32 ChunkY)
{
	const FIntPoint Key(ChunkX, ChunkY);
	if (TObjectPtr<UAstrosolMoonInvokerComponent>* Existing = SurfaceColumnInvokers.Find(Key))
	{
		return Existing->Get();
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker surface column"),
			TEXT("UAstrosolMoonInvokerComponent::FindOrAddColumnInvoker"),
			TEXT("Primary invoker has no owner, so a surface column invoker could not be created"));
		return nullptr;
	}

	UAstrosolMoonInvokerComponent* Column = NewObject<UAstrosolMoonInvokerComponent>(Owner, NAME_None, RF_Transient);
	if (!Column)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker surface column"),
			TEXT("UAstrosolMoonInvokerComponent::FindOrAddColumnInvoker"),
			TEXT("Could not create a surface column invoker"));
		return nullptr;
	}

	Column->bSurfaceColumn = true;
	Column->bUseForLOD = true;
	Column->bUseForCollisions = false;
	// PROTECTED FIX: the player sets load order. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Column invokers do not drive priorities, so the plugin meshes the chunks closest to the
	// player first.
	Column->bUseForPriorities = false;
	Column->bSpawnHold = false;
	Column->bNearDeepLoad = false;
	Column->bForceNeighborhood = false;
	Column->bUnderground = false;
	Column->SetupAttachment(Owner->GetRootComponent());
	// Keep each column on its world chunk. Attachment without absolute location
	// would drag the invoker with the player between stream-timer updates.
	Column->SetUsingAbsoluteLocation(true);
	Column->SetUsingAbsoluteRotation(true);
	Column->SetUsingAbsoluteScale(true);
	Column->RegisterComponent();
	// PROTECTED FIX: enable column invokers once. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Enabling an already enabled invoker raised Voxel Plugin errors when stopping play.
	if (!Column->IsInvokerEnabled())
	{
		Column->EnableInvoker();
	}
	SurfaceColumnInvokers.Add(Key, Column);
	return Column;
}

void UAstrosolMoonInvokerComponent::ClearSurfaceColumns()
{
	for (TPair<FIntPoint, TObjectPtr<UAstrosolMoonInvokerComponent>>& Pair : SurfaceColumnInvokers)
	{
		if (UAstrosolMoonInvokerComponent* Column = Pair.Value.Get())
		{
			Column->DestroyComponent();
		}
	}
	SurfaceColumnInvokers.Reset();
	bSurfaceColumnsActive = false;
}

// PROTECTED FIX: thin surface streaming. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Surface play loads only sky-facing chunks, plus one chunk below in the near ring,
// nearest first. Loading deep ground under the surface made terrain loading slow.
void UAstrosolMoonInvokerComponent::UpdateSurfaceColumns()
{
	if (!IsPrimarySurfaceInvoker())
	{
		return;
	}

	const bool bWantSurface = !bSpawnHold && !bUnderground;
	if (!bWantSurface)
	{
		if (bSurfaceColumnsActive || SurfaceColumnInvokers.Num() > 0)
		{
			ClearSurfaceColumns();
			UVoxelInvokerComponentBase::RefreshAllVoxelInvokers();
		}
		return;
	}

	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		if (!bLoggedMissingWorld)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonInvoker surface stream"),
				TEXT("UAstrosolMoonInvokerComponent::UpdateSurfaceColumns"),
				TEXT("Voxel world was missing or not created, so sky-facing surface columns could not update"));
			bLoggedMissingWorld = true;
		}
		return;
	}
	CachedVoxelWorld = VoxelWorld;
	bLoggedMissingWorld = false;

	const FAstrosolMoonGeneratorInstance* Generator = GetGeneratorInstance(VoxelWorld);
	if (!Generator)
	{
		return;
	}
	PruneCavePrepare();
	const IAstrosolCaveOpenings* CaveOpenings = GetCaveOpenings(VoxelWorld);

	const float VoxelSize = FMath::Max(VoxelWorld->VoxelSize, 1.0f);
	const int32 ChunkSize = AstrosolMoonInvoker::ChunkSizeVoxels();
	const FIntVector Center = VoxelWorld->GlobalToLocal(GetComponentLocation());
	const int32 LodXY = FMath::Max(FMath::CeilToInt(LodRangeCm / VoxelSize), 1);
	const int32 Sky = FMath::Max(FMath::CeilToInt(SkyLoadCm / VoxelSize), 1);
	const int32 SurfaceDown = FMath::Max(FMath::CeilToInt(SurfaceLoadDepthCm / VoxelSize), 1);
	const int32 NearChunkRadius = FMath::Max(
		1,
		FMath::CeilToInt(NearLoadRangeCm / (static_cast<float>(ChunkSize) * VoxelSize)));
	const int32 NearBelow = FMath::Max(FMath::CeilToInt(NearLoadDepthCm / VoxelSize), ChunkSize);
	const int32 PlayerChunkX = AstrosolMoonInvoker::FloorDiv(Center.X, ChunkSize);
	const int32 PlayerChunkY = AstrosolMoonInvoker::FloorDiv(Center.Y, ChunkSize);
	const int32 MinChunkX = AstrosolMoonInvoker::FloorDiv(Center.X - LodXY, ChunkSize);
	const int32 MaxChunkX = AstrosolMoonInvoker::FloorDiv(Center.X + LodXY - 1, ChunkSize);
	const int32 MinChunkY = AstrosolMoonInvoker::FloorDiv(Center.Y - LodXY, ChunkSize);
	const int32 MaxChunkY = AstrosolMoonInvoker::FloorDiv(Center.Y + LodXY - 1, ChunkSize);

	TSet<FIntPoint> Keep;
	bool bBoundsChanged = !bSurfaceColumnsActive;

	TArray<FIntPoint> ColumnOrder;
	for (int32 ChunkY = MinChunkY; ChunkY <= MaxChunkY; ++ChunkY)
	{
		for (int32 ChunkX = MinChunkX; ChunkX <= MaxChunkX; ++ChunkX)
		{
			ColumnOrder.Add(FIntPoint(ChunkX, ChunkY));
		}
	}
	ColumnOrder.Sort([PlayerChunkX, PlayerChunkY](const FIntPoint& A, const FIntPoint& B)
	{
		const int32 DistA = FMath::Max(FMath::Abs(A.X - PlayerChunkX), FMath::Abs(A.Y - PlayerChunkY));
		const int32 DistB = FMath::Max(FMath::Abs(B.X - PlayerChunkX), FMath::Abs(B.Y - PlayerChunkY));
		if (DistA != DistB)
		{
			return DistA < DistB;
		}
		if (A.Y != B.Y)
		{
			return A.Y < B.Y;
		}
		return A.X < B.X;
	});

	for (const FIntPoint& Key : ColumnOrder)
	{
			const int32 ChunkX = Key.X;
			const int32 ChunkY = Key.Y;
			Keep.Add(Key);

			FVector2D Heights;
			if (const FVector2D* Cached = CachedColumnHeights.Find(Key))
			{
				Heights = *Cached;
			}
			else
			{
				const float MinX = static_cast<float>(ChunkX * ChunkSize);
				const float MinY = static_cast<float>(ChunkY * ChunkSize);
				const float MaxX = MinX + static_cast<float>(ChunkSize - 1);
				const float MaxY = MinY + static_cast<float>(ChunkSize - 1);
				const float MidX = 0.5f * (MinX + MaxX);
				const float MidY = 0.5f * (MinY + MaxY);
				const float SampleXY[5][2] = {
					{MinX, MinY},
					{MaxX, MinY},
					{MinX, MaxY},
					{MaxX, MaxY},
					{MidX, MidY},
				};
				float MinHeight = TNumericLimits<float>::Max();
				float MaxHeight = TNumericLimits<float>::Lowest();
				int32 Hits = 0;
				for (int32 SampleIndex = 0; SampleIndex < 5; ++SampleIndex)
				{
					float Height = 0.0f;
					if (SampleSkySurfaceZ(*Generator, SampleXY[SampleIndex][0], SampleXY[SampleIndex][1], Height))
					{
						MinHeight = FMath::Min(MinHeight, Height);
						MaxHeight = FMath::Max(MaxHeight, Height);
						++Hits;
					}
				}
				if (Hits <= 0)
				{
					AstrosolLogFailure(
						TEXT("AstrosolMoonInvoker surface column"),
						TEXT("UAstrosolMoonInvokerComponent::UpdateSurfaceColumns"),
						FString::Printf(TEXT("Chunk %d,%d had no sky-facing surface sample"), ChunkX, ChunkY));
					continue;
				}
				Heights = FVector2D(MinHeight, MaxHeight);
				CachedColumnHeights.Add(Key, Heights);
			}

			const bool bNear = FMath::Abs(ChunkX - PlayerChunkX) <= NearChunkRadius
				&& FMath::Abs(ChunkY - PlayerChunkY) <= NearChunkRadius;
			const int32 MinSurfaceChunkZ = AstrosolMoonInvoker::FloorDiv(FMath::FloorToInt(Heights.X), ChunkSize) * ChunkSize;
			const int32 MaxSurfaceChunkZ = AstrosolMoonInvoker::FloorDiv(FMath::FloorToInt(Heights.Y), ChunkSize) * ChunkSize;
			// Sky-visible crater floors and walls sit in the min/max surface span.
			// Buried ground stays above this cap: at most stream_surface_load_depth_m
			// below the highest sky-facing sample in the column.
			const int32 CraterCapZ = AstrosolMoonInvoker::FloorDiv(
				FMath::FloorToInt(Heights.Y) - SurfaceDown,
				ChunkSize) * ChunkSize;
			int32 LoadMinZ = FMath::Max(MinSurfaceChunkZ, CraterCapZ);
			if (bNear)
			{
				LoadMinZ -= NearBelow;
			}
			// Cave openings: only a column that holds an opening loads down to that floor,
			// and never deeper than stream_surface_load_depth_m below the highest sky-facing
			// sample. FindOpeningFloor never builds. If the cells are not ready, prepare them
			// on a background worker and retry on a later stream-timer tick. Never build caves
			// on the game thread.
			if (CaveOpenings)
			{
				const double ColMinX = static_cast<double>(ChunkX * ChunkSize);
				const double ColMinY = static_cast<double>(ChunkY * ChunkSize);
				const double ColMaxX = static_cast<double>((ChunkX + 1) * ChunkSize);
				const double ColMaxY = static_cast<double>((ChunkY + 1) * ChunkSize);
				float FloorZ = 0.0f;
				bool bReady = false;
				if (CaveOpenings->FindOpeningFloor(ColMinX, ColMinY, ColMaxX, ColMaxY, FloorZ, bReady))
				{
					const int32 FloorChunkZ = AstrosolMoonInvoker::FloorDiv(FMath::FloorToInt(FloorZ), ChunkSize) * ChunkSize;
					LoadMinZ = FMath::Min(LoadMinZ, FMath::Max(FloorChunkZ, CraterCapZ));
				}
				else if (!bReady)
				{
					RequestCavePrepare(*CaveOpenings, Key, ColMinX, ColMinY, ColMaxX, ColMaxY);
				}
			}
			const int32 LoadMaxZ = MaxSurfaceChunkZ + ChunkSize + Sky;
			const FVoxelIntBox NewBounds(
				FIntVector(ChunkX * ChunkSize, ChunkY * ChunkSize, LoadMinZ),
				FIntVector((ChunkX + 1) * ChunkSize, (ChunkY + 1) * ChunkSize, LoadMaxZ));

			UAstrosolMoonInvokerComponent* Column = FindOrAddColumnInvoker(ChunkX, ChunkY);
			if (!Column)
			{
				continue;
			}

			const FVector ColumnWorld = VoxelWorld->LocalToGlobal(FIntVector(
				ChunkX * ChunkSize + ChunkSize / 2,
				ChunkY * ChunkSize + ChunkSize / 2,
				MaxSurfaceChunkZ));
			Column->SetWorldLocation(ColumnWorld);
			if (Column->SurfaceColumnBounds.Min != NewBounds.Min || Column->SurfaceColumnBounds.Max != NewBounds.Max)
			{
				Column->SurfaceColumnBounds = NewBounds;
				bBoundsChanged = true;
			}
			Column->bUseForLOD = true;
			Column->bUseForCollisions = false;
	}

	TArray<FIntPoint> Stale;
	for (const TPair<FIntPoint, TObjectPtr<UAstrosolMoonInvokerComponent>>& Pair : SurfaceColumnInvokers)
	{
		if (!Keep.Contains(Pair.Key))
		{
			Stale.Add(Pair.Key);
		}
	}
	for (const FIntPoint& Key : Stale)
	{
		if (TObjectPtr<UAstrosolMoonInvokerComponent>* Column = SurfaceColumnInvokers.Find(Key))
		{
			if (Column->Get())
			{
				Column->Get()->DestroyComponent();
			}
		}
		SurfaceColumnInvokers.Remove(Key);
		bBoundsChanged = true;
	}

	const bool bWasSurfaceColumnsActive = bSurfaceColumnsActive;
	bSurfaceColumnsActive = SurfaceColumnInvokers.Num() > 0;
	if (bSurfaceColumnsActive && !bWasSurfaceColumnsActive && !bLoggedSurfaceColumnStart)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker surface column start"),
			TEXT("UAstrosolMoonInvokerComponent::UpdateSurfaceColumns"),
			FString::Printf(
				TEXT("First sky-facing surface columns started with %d column invokers"),
				SurfaceColumnInvokers.Num()));
		bLoggedSurfaceColumnStart = true;
	}
	if (bBoundsChanged)
	{
		UVoxelInvokerComponentBase::RefreshAllVoxelInvokers();
	}
}

FIntVector UAstrosolMoonInvokerComponent::GetInvokerVoxelPosition_Implementation(AVoxelWorldInterface* VoxelWorld) const
{
	if (!VoxelWorld)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker position"),
			TEXT("UAstrosolMoonInvokerComponent::GetInvokerVoxelPosition_Implementation"),
			TEXT("Invoker has no voxel world"));
		return FIntVector::ZeroValue;
	}
	const FIntVector Position = VoxelWorld->GlobalToLocal(GetComponentLocation());
	LogPlaySpawnInvokerIfNeeded(VoxelWorld);
	return Position;
}

FVoxelInvokerSettings UAstrosolMoonInvokerComponent::GetInvokerSettings_Implementation(AVoxelWorldInterface* VoxelWorld) const
{
	FVoxelInvokerSettings Settings;
	if (!VoxelWorld)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMoonInvoker world"),
			TEXT("UAstrosolMoonInvokerComponent::GetInvokerSettings_Implementation"),
			TEXT("Invoker has no voxel world"));
		return Settings;
	}

	const AVoxelWorld* World = Cast<AVoxelWorld>(VoxelWorld);
	const float VoxelSize = FMath::Max(World ? World->VoxelSize : 100.0f, 1.0f);
	const FIntVector Center = GetInvokerVoxelPosition(VoxelWorld);
	const float UseLodCm = bSpawnHold ? SpawnRangeCm : LodRangeCm;
	const int32 LodXY = FMath::Max(FMath::CeilToInt(UseLodCm / VoxelSize), 1);
	const int32 ColXY = FMath::Max(FMath::CeilToInt(CollisionRangeCm / VoxelSize), 1);
	const int32 Sky = FMath::Max(FMath::CeilToInt(SkyLoadCm / VoxelSize), 1);
	const int32 Under = FMath::Max(FMath::CeilToInt(UndergroundLoadRangeCm / VoxelSize), 1);

	Settings.bUseForLOD = bUseForLOD;
	Settings.LODToSet = LODToSet;
	if (bSurfaceColumn)
	{
		Settings.bUseForLOD = bUseForLOD;
		Settings.LODBounds = SurfaceColumnBounds;
		Settings.bUseForCollisions = false;
		Settings.bUseForNavmesh = false;
		return Settings;
	}
	if (bNearDeepLoad)
	{
		// PROTECTED FIX: no deep near load. Keep this fix; see "Protected fixes" in GAME_RULES.md.
		// Do not bring back the 192 m deep load around the player.
		// The 192 m near box is gone. Surface depth now follows sky-facing columns.
		Settings.bUseForLOD = false;
		Settings.LODBounds = FVoxelIntBox(Center, Center + FIntVector(1, 1, 1));
	}
	else if (bUnderground || bForceNeighborhood)
	{
		Settings.LODBounds = FVoxelIntBox(
			Center - FIntVector(Under, Under, Under),
			Center + FIntVector(Under, Under, Under));
	}
	else if (bSpawnHold)
	{
		if (AVoxelWorld* MutableWorld = Cast<AVoxelWorld>(VoxelWorld))
		{
			CacheSpawnSurfaceIfNeeded(MutableWorld);
		}
		if (!bHaveSpawnSurface)
		{
			DisableSpawnLoadUntilSurfaceCached(Settings);
			return Settings;
		}
		const int32 SpawnFloorZ = ComputeSpawnFloorZ();
		Settings.LODBounds = FVoxelIntBox(
			FIntVector(Center.X - LodXY, Center.Y - LodXY, SpawnFloorZ),
			FIntVector(Center.X + LodXY, Center.Y + LodXY, Center.Z + Sky));
	}
	else
	{
		// Surface LOD is the sky-facing column invokers. Keep collision on this box.
		Settings.bUseForLOD = false;
		Settings.LODBounds = FVoxelIntBox(
			FIntVector(Center.X - LodXY, Center.Y - LodXY, Center.Z - Sky),
			FIntVector(Center.X + LodXY, Center.Y + LodXY, Center.Z + Sky));
	}

	Settings.bUseForCollisions = bUseForCollisions;
	const int32 CollisionXY = bSpawnHold ? FMath::Max(FMath::CeilToInt(SpawnRangeCm / VoxelSize), 1) : ColXY;
	const int32 CollisionDown = (bSpawnHold && bHaveSpawnSurface) ? ComputeSpawnDownVoxels(Center, VoxelSize) : ColXY;
	const int32 CollisionMinZ = (bSpawnHold && bHaveSpawnSurface) ? ComputeSpawnFloorZ() : Center.Z - CollisionDown;
	Settings.CollisionsBounds = FVoxelIntBox(
		FIntVector(Center.X - CollisionXY, Center.Y - CollisionXY, CollisionMinZ),
		FIntVector(Center.X + CollisionXY, Center.Y + CollisionXY, Center.Z + CollisionXY));
	Settings.bUseForNavmesh = false;

	if (IsPrimarySurfaceInvoker() && bSpawnHold && bHaveSpawnSurface)
	{
		if (!bLoggedSpawnLodBounds)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonInvoker spawn LOD bounds"),
				TEXT("UAstrosolMoonInvokerComponent::GetInvokerSettings_Implementation"),
				FString::Printf(
					TEXT("Spawn LOD bounds min=(%d, %d, %d) max=(%d, %d, %d) around invoker (%d, %d, %d) after surface cache Z=%.2f"),
					Settings.LODBounds.Min.X,
					Settings.LODBounds.Min.Y,
					Settings.LODBounds.Min.Z,
					Settings.LODBounds.Max.X,
					Settings.LODBounds.Max.Y,
					Settings.LODBounds.Max.Z,
					Center.X,
					Center.Y,
					Center.Z,
					CachedSpawnSurfaceZ));
			bLoggedSpawnLodBounds = true;
		}
		if (!bLoggedSpawnCollisionBounds)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMoonInvoker spawn collision bounds"),
				TEXT("UAstrosolMoonInvokerComponent::GetInvokerSettings_Implementation"),
				FString::Printf(
					TEXT("Spawn collision bounds min=(%d, %d, %d) max=(%d, %d, %d) around invoker (%d, %d, %d) after surface cache Z=%.2f"),
					Settings.CollisionsBounds.Min.X,
					Settings.CollisionsBounds.Min.Y,
					Settings.CollisionsBounds.Min.Z,
					Settings.CollisionsBounds.Max.X,
					Settings.CollisionsBounds.Max.Y,
					Settings.CollisionsBounds.Max.Z,
					Center.X,
					Center.Y,
					Center.Z,
					CachedSpawnSurfaceZ));
			bLoggedSpawnCollisionBounds = true;
		}
	}
	return Settings;
}
