#include "AstrosolGameMode.h"
#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolGameConfig.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolTerrainMaterials.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "IVoxelPool.h"
#include "VoxelWorld.h"

namespace AstrosolGameMode
{
	constexpr float DefaultGravityMs2 = 5.0f;
	constexpr float MinGravityMs2 = 0.5f;

	float ReadGravityMs2()
	{
		const float Gravity = AstrosolGameConfig::GetFloat(TEXT("gravity"), DefaultGravityMs2);
		if (!FMath::IsFinite(Gravity) || Gravity <= 0.0f)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode gravity"),
				TEXT("AstrosolGameMode::ReadGravityMs2"),
				FString::Printf(TEXT("gravity %.3f is not a usable downward acceleration; using %.3f"), Gravity, DefaultGravityMs2));
			return DefaultGravityMs2;
		}
		if (Gravity < MinGravityMs2)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode gravity"),
				TEXT("AstrosolGameMode::ReadGravityMs2"),
				FString::Printf(TEXT("gravity %.3f is below %.3f; using %.3f"), Gravity, MinGravityMs2, MinGravityMs2));
			return MinGravityMs2;
		}
		return Gravity;
	}

	void ApplyWorldGravity(UWorld* World)
	{
		if (!World)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode world gravity"),
				TEXT("AstrosolGameMode::ApplyWorldGravity"),
				TEXT("World was missing, so configured gravity could not be written"));
			return;
		}

		AWorldSettings* Settings = World->GetWorldSettings();
		if (!Settings)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode world gravity"),
				TEXT("AstrosolGameMode::ApplyWorldGravity"),
				TEXT("World settings were missing, so configured gravity could not be written"));
			return;
		}

		const float GravityZ = -ReadGravityMs2() * 100.0f;
		Settings->bGlobalGravitySet = true;
		Settings->GlobalGravityZ = GravityZ;
		Settings->WorldGravityZ = GravityZ;
		Settings->bWorldGravitySet = true;
	}

	void ApplyUnlockedFrameRate()
	{
		if (IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync")))
		{
			VSync->Set(1, ECVF_SetByProjectSetting);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode vsync"),
				TEXT("AstrosolGameMode::ApplyUnlockedFrameRate"),
				TEXT("r.VSync console variable was not found"));
		}

		if (IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
		{
			MaxFps->Set(0.0f, ECVF_SetByProjectSetting);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode max fps"),
				TEXT("AstrosolGameMode::ApplyUnlockedFrameRate"),
				TEXT("t.MaxFPS console variable was not found"));
		}

		if (IConsoleVariable* VirtualShadows = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable")))
		{
			VirtualShadows->Set(0, ECVF_SetByProjectSetting);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode virtual shadows"),
				TEXT("AstrosolGameMode::ApplyUnlockedFrameRate"),
				TEXT("r.Shadow.Virtual.Enable console variable was not found"));
		}

		if (GEngine)
		{
			GEngine->bSmoothFrameRate = false;
			GEngine->bUseFixedFrameRate = false;
			GEngine->FixedFrameRate = 0.0f;
		}

		UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
		if (!Settings)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode frame settings"),
				TEXT("AstrosolGameMode::ApplyUnlockedFrameRate"),
				TEXT("Game user settings were not available to keep v-sync on and unlock FPS"));
			return;
		}

		Settings->SetVSyncEnabled(true);
		Settings->SetFrameRateLimit(0.0f);
		Settings->ApplyNonResolutionSettings();
	}
}

AAstrosolGameMode::AAstrosolGameMode()
{
	DefaultPawnClass = AAstrosolCharacter::StaticClass();
	if (!DefaultPawnClass)
	{
		AstrosolLogFailure(
			TEXT("AstrosolGameMode default pawn"),
			TEXT("AAstrosolGameMode::AAstrosolGameMode"),
			TEXT("AAstrosolCharacter class was not available"));
	}
}

void AAstrosolGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	AstrosolGameConfig::LoadForGame();
	UAstrosolContentRegistry::LoadAtStartup();
	AstrosolGameMode::ApplyUnlockedFrameRate();
	Super::InitGame(MapName, Options, ErrorMessage);
	AstrosolGameMode::ApplyWorldGravity(GetWorld());
	ApplyVoxelPoolPrioritiesBeforeCreate(false);
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			AstrosolTerrainMaterials::ApplyToWorld(*It);
			break;
		}
	}
}

void AAstrosolGameMode::StartPlay()
{
	ApplyVoxelPoolPrioritiesBeforeCreate(false);
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			AstrosolTerrainMaterials::ApplyToWorld(*It);
			break;
		}
	}
	Super::StartPlay();
	ApplyVoxelPoolPrioritiesBeforeCreate(true);
	if (UWorld* World = GetWorld())
	{
		if (UAstrosolSoundBoard* Board = World->GetSubsystem<UAstrosolSoundBoard>())
		{
			Board->StartBed();
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode sound board"),
				TEXT("AAstrosolGameMode::StartPlay"),
				TEXT("Sound board subsystem was missing at play begin"));
		}
	}
}

// PROTECTED FIX: ranked voxel pool priorities. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Earlier setups gave several categories the same top priority and let mining rewrite
// them, and terrain loading and underfoot collision were unreliable. Keep this order and
// keep game mode the only writer. Do not create the voxel pool or recreate the voxel world
// here; that caused the CreateGlobalPool warning.
void AAstrosolGameMode::ApplyVoxelPoolPrioritiesBeforeCreate(bool bLogIfMissing)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		if (bLogIfMissing)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode voxel pool priorities"),
				TEXT("AAstrosolGameMode::ApplyVoxelPoolPrioritiesBeforeCreate"),
				TEXT("World was missing, so spawn cook and mine mesh priorities could not be written before the voxel pool create"));
		}
		return;
	}

	AVoxelWorld* VoxelWorld = nullptr;
	for (TActorIterator<AVoxelWorld> It(World); It; ++It)
	{
		VoxelWorld = *It;
		break;
	}
	if (!VoxelWorld)
	{
		if (bLogIfMissing)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode voxel pool priorities"),
				TEXT("AAstrosolGameMode::ApplyVoxelPoolPrioritiesBeforeCreate"),
				TEXT("Voxel world was missing, so spawn cook and mine mesh priorities could not be written before the voxel pool create"));
		}
		return;
	}

	if (VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolGameMode voxel pool priorities"),
			TEXT("AAstrosolGameMode::ApplyVoxelPoolPrioritiesBeforeCreate"),
			TEXT("Voxel world was already created, so spawn cook and mine mesh priorities stay on the actor and the live pool keeps the priorities from world create"));
		return;
	}

	// Pool priorities freeze at create. Game mode is the only writer of
	// PriorityCategories, and the values are strictly descending so MeshMerge
	// and RenderOctree do not share a category. RenderOctree stays at the
	// plugin max so LOD work starts meshing. MeshMerge sits just below so a
	// finished chunk can show without waiting for the rest of the mesh queue.
	// AsyncEditFunctions stays above cook and visible meshing so AddSphereAsync
	// placement can run. CollisionCooking stays above visible collision meshing
	// so the underfoot chunk can cook while that mesh queue is still filling.
	// Visible collision meshing and visible meshing keep the plugin defaults
	// of 100 and 10. CollisionsChunksMeshing and ChunksMeshing stay at the
	// plugin defaults of 1 and 0. A break still holds queued LOD until the
	// edited remesh is on screen.
	// Dither and visible-chunk collisions are also written here so mining does
	// not RecreateRender after the first load.
	// NumberOfThreads stays on the voxel world; this path does not create the pool.
	constexpr int32 RenderOctreePriority = 1000000;
	constexpr int32 MeshMergePriority = 100000;
	constexpr int32 AsyncEditFunctionsPriority = 10000;
	constexpr int32 CollisionCookPriority = 5000;
	constexpr int32 VisibleCollisionMeshPriority = 100;
	constexpr int32 VisibleMeshPriority = 10;
	VoxelWorld->PriorityCategories.Add(EVoxelTaskType::RenderOctree, RenderOctreePriority);
	VoxelWorld->PriorityCategories.Add(EVoxelTaskType::MeshMerge, MeshMergePriority);
	VoxelWorld->PriorityCategories.Add(EVoxelTaskType::AsyncEditFunctions, AsyncEditFunctionsPriority);
	VoxelWorld->PriorityCategories.Add(EVoxelTaskType::CollisionCooking, CollisionCookPriority);
	VoxelWorld->PriorityCategories.Add(EVoxelTaskType::VisibleCollisionsChunksMeshing, VisibleCollisionMeshPriority);
	VoxelWorld->PriorityCategories.Add(EVoxelTaskType::VisibleChunksMeshing, VisibleMeshPriority);
	VoxelWorld->bDitherChunks = false;
	VoxelWorld->bComputeVisibleChunksCollisions = false;
	VoxelWorld->VisibleChunksCollisionsMaxLOD = 0;
	// Plugin default is false, which lets sunlight leak through thin voxel walls.
	VoxelWorld->PrimitiveSettings.bCastShadowAsTwoSided = true;
}
