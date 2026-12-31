#include "AstrosolMinimap.h"

#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolDropPod.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolWorldLayout.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RHITypes.h"
#include "Tasks/Task.h"
#include "TextureResource.h"
#include "VoxelData/VoxelData.h"
#include "VoxelData/VoxelDataLock.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelIntBox.h"
#include "VoxelUtilities/VoxelMathUtilities.h"
#include "VoxelValue.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"
#include <atomic>
#include <limits>

namespace AstrosolMinimap
{
	constexpr int32 Size = 192;
	constexpr int32 Margin = 12;
	constexpr int32 EditTile = 8;
	constexpr int32 CaveUp = 6;
	constexpr int32 CaveDown = 14;
	constexpr int32 CaveReach = 3;
	constexpr float RebuildAfterM = 10.0f;
	constexpr float CaveRebuildAfterM = 2.5f;
	constexpr float ReshadeAfterM = 0.5f;
	constexpr float UndergroundBelowM = 3.0f;
	constexpr double EditDelaySeconds = 0.4;
	constexpr float Empty = std::numeric_limits<float>::lowest();
	const FLinearColor Near(0.80f, 0.92f, 0.90f);
	const FLinearColor Far(0.10f, 0.11f, 0.11f);

	struct FEditTile
	{
		float MinZ = 0.0f;
		float MaxZ = 0.0f;
	};

	struct FField
	{
		FIntPoint Min = FIntPoint::ZeroValue;
		int32 Step = 1;
		float RefZ = 0.0f;
		bool bUnderground = false;
		TArray<float> Heights;
	};

	struct FJob
	{
		UE::Tasks::FTask Task;
		std::atomic<bool> bCancel{ false };
		TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
		TVoxelSharedPtr<FVoxelData> Data;
		FVector Feet = FVector::ZeroVector;
		bool bFixedGround = false;
		bool bWasUnderground = false;
		float HoleM = 8.0f;
		TMap<FIntPoint, FEditTile> Edits;
		FField Field;
	};

	/** A block of voxels read in one go. */
	struct FBlock
	{
		FVoxelIntBox Bounds;
		TArray<FVoxelValue> Values;

		bool Read(const FJob& Job, const FVoxelIntBox& Wanted)
		{
			if (!Wanted.Intersect(Job.Data->WorldBounds))
			{
				return false;
			}
			Bounds = Wanted.Overlap(Job.Data->WorldBounds);
			if (!Bounds.IsValid())
			{
				return false;
			}
			if (const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Job.Generator->GetWorldLayout())
			{
				Layout->PrepareArea(Bounds, 0);
			}
			FVoxelReadScopeLock Lock(*Job.Data, Bounds, TEXT("AstrosolMinimap"));
			Values = Job.Data->GetValues(Bounds);
			return static_cast<uint64>(Values.Num()) == Bounds.Count();
		}

		bool Has(int32 X, int32 Y) const { return X >= Bounds.Min.X && Y >= Bounds.Min.Y && X < Bounds.Max.X && Y < Bounds.Max.Y; }
		float At(int32 X, int32 Y, int32 Z) const { return Values[FVoxelUtilities::Get3DIndex(Bounds.Size(), X, Y, Z, Bounds.Min)].ToFloat(); }
		bool Air(int32 X, int32 Y, int32 Z) const { return Z >= Bounds.Max.Z || (Z >= Bounds.Min.Z && At(X, Y, Z) > 0.0f); }

		/** Height where the ground meets the air below Z. False when none is found. */
		bool Floor(int32 X, int32 Y, int32 Z, float& Out) const
		{
			Z = FMath::Min(Z, Bounds.Max.Z - 1);
			float Above = 1.0f;
			for (; Z >= Bounds.Min.Z; --Z)
			{
				const float Here = At(X, Y, Z);
				if (Here <= 0.0f)
				{
					Out = Z + FMath::Clamp(-Here / FMath::Max(Above - Here, 0.0001f), 0.0f, 1.0f);
					return true;
				}
				Above = Here;
			}
			return false;
		}
	};

	FIntPoint TileOf(int32 X, int32 Y)
	{
		return FIntPoint(FMath::FloorToInt32(X / static_cast<float>(EditTile)), FMath::FloorToInt32(Y / static_cast<float>(EditTile)));
	}

	bool IsUnderRoof(const FJob& Job, float Surface)
	{
		// A little slack keeps the map from flipping back and forth at a cave mouth.
		if (Job.Feet.Z > Surface - (Job.bWasUnderground ? UndergroundBelowM - 1.0f : UndergroundBelowM))
		{
			return false;
		}
		const FIntVector C(FMath::RoundToInt32(Job.Feet.X), FMath::RoundToInt32(Job.Feet.Y), FMath::RoundToInt32(Job.Feet.Z) + 1);
		FBlock Block;
		if (!Block.Read(Job, FVoxelIntBox(C, FIntVector(C.X + 1, C.Y + 1, FMath::CeilToInt32(Surface) + 4))))
		{
			return false;
		}
		for (int32 Z = Block.Bounds.Min.Z; Z < Block.Bounds.Max.Z; ++Z)
		{
			if (!Block.Air(C.X, C.Y, Z))
			{
				return true;
			}
		}
		return false;
	}

	void BuildSurface(FJob& Job)
	{
		FField& F = Job.Field;
		TArray<float> Base;
		Base.SetNumUninitialized(Size * Size);
		Job.Generator->SampleHeightGridUncached(F.Min.X, F.Min.Y, F.Step, Size, Size, Base.GetData());
		F.Heights = Base;
		const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Job.Generator->GetWorldLayout();
		if (const IAstrosolCaveOpenings* Openings = Layout.IsValid() ? Layout->GetCaveOpenings() : nullptr)
		{
			Openings->LowerHeights(F.Min.X, F.Min.Y, F.Step, Size, Size, 0.0f, F.Heights.GetData());
		}
		for (int32 I = 0; I < Size * Size; ++I)
		{
			if (Base[I] - F.Heights[I] > 1.0f)
			{
				F.Heights[I] = Empty;
			}
		}

		const int32 Span = Size * F.Step;
		for (const TPair<FIntPoint, FEditTile>& Edit : Job.Edits)
		{
			if (Job.bCancel.load(std::memory_order_relaxed))
			{
				return;
			}
			const FIntPoint T0 = Edit.Key * EditTile;
			if (T0.X + EditTile <= F.Min.X || T0.Y + EditTile <= F.Min.Y || T0.X >= F.Min.X + Span || T0.Y >= F.Min.Y + Span)
			{
				continue;
			}
			const int32 X0 = FMath::Max(FMath::DivideAndRoundUp(T0.X - F.Min.X, F.Step), 0);
			const int32 Y0 = FMath::Max(FMath::DivideAndRoundUp(T0.Y - F.Min.Y, F.Step), 0);
			const int32 X1 = FMath::Min(FMath::DivideAndRoundUp(T0.X + EditTile - F.Min.X, F.Step), Size);
			const int32 Y1 = FMath::Min(FMath::DivideAndRoundUp(T0.Y + EditTile - F.Min.Y, F.Step), Size);
			if (X0 >= X1 || Y0 >= Y1)
			{
				continue;
			}
			float Low = Edit.Value.MinZ, High = Edit.Value.MaxZ;
			for (int32 Y = Y0; Y < Y1; ++Y)
			{
				for (int32 X = X0; X < X1; ++X)
				{
					Low = FMath::Min(Low, Base[Y * Size + X]);
					High = FMath::Max(High, Base[Y * Size + X]);
				}
			}
			FBlock Block;
			const int32 Bottom = FMath::Max(FMath::FloorToInt32(Low - Job.HoleM) - 2, FMath::FloorToInt32(High) - 200);
			if (!Block.Read(Job, FVoxelIntBox(FIntVector(T0.X, T0.Y, Bottom), FIntVector(T0.X + EditTile, T0.Y + EditTile, FMath::CeilToInt32(High) + 3))))
			{
				continue;
			}
			for (int32 Y = Y0; Y < Y1; ++Y)
			{
				for (int32 X = X0; X < X1; ++X)
				{
					const int32 VX = F.Min.X + X * F.Step, VY = F.Min.Y + Y * F.Step;
					if (!Block.Has(VX, VY))
					{
						continue;
					}
					const int32 I = Y * Size + X;
					float Top = 0.0f;
					const bool bFound = Block.Floor(VX, VY, Block.Bounds.Max.Z - 1, Top);
					const bool bWasHole = F.Heights[I] == Empty;
					// A cave opening stays a hole unless the player has filled it in.
					const bool bHole = !bFound || Base[I] - Top > (bWasHole ? 1.0f : Job.HoleM);
					F.Heights[I] = bHole ? Empty : Top;
				}
			}
		}
	}

	void BuildUnderground(FJob& Job)
	{
		FField& F = Job.Field;
		F.Heights.Init(Empty, Size * Size);
		const int32 Level = FMath::RoundToInt32(F.RefZ) + 1;
		constexpr int32 Chunk = 32;
		for (int32 CY = 0; CY < Size; CY += Chunk)
		{
			for (int32 CX = 0; CX < Size; CX += Chunk)
			{
				if (Job.bCancel.load(std::memory_order_relaxed))
				{
					return;
				}
				FBlock Block;
				const FIntVector B0(F.Min.X + CX * F.Step, F.Min.Y + CY * F.Step, Level - CaveDown);
				const FIntVector B1(B0.X + Chunk * F.Step, B0.Y + Chunk * F.Step, Level + CaveUp + 1);
				if (!Block.Read(Job, FVoxelIntBox(B0, B1)))
				{
					continue;
				}
				for (int32 Y = CY; Y < CY + Chunk; ++Y)
				{
					for (int32 X = CX; X < CX + Chunk; ++X)
					{
						const int32 VX = F.Min.X + X * F.Step, VY = F.Min.Y + Y * F.Step;
						if (!Block.Has(VX, VY))
						{
							continue;
						}
						// The open space nearest the player's level, so sloping tunnels stay on the map.
						for (int32 K = 0; K <= CaveReach * 2; ++K)
						{
							const int32 Z = Level + ((K & 1) ? (K + 1) / 2 : -(K / 2));
							if (Z < Block.Bounds.Min.Z || Z >= Block.Bounds.Max.Z || !Block.Air(VX, VY, Z))
							{
								continue;
							}
							float Top = 0.0f;
							F.Heights[Y * Size + X] = Block.Floor(VX, VY, Z, Top) ? Top : static_cast<float>(Block.Bounds.Min.Z);
							break;
						}
					}
				}
			}
		}
	}

	void Build(FJob& Job)
	{
		FField& F = Job.Field;
		const int32 Half = Size * F.Step / 2;
		F.Min = FIntPoint(FMath::RoundToInt32(Job.Feet.X / F.Step) * F.Step - Half, FMath::RoundToInt32(Job.Feet.Y / F.Step) * F.Step - Half);
		F.RefZ = static_cast<float>(Job.Feet.Z);
		F.bUnderground = !Job.bFixedGround && IsUnderRoof(Job, Job.Generator->SampleHeightUncached(Job.Feet.X, Job.Feet.Y));
		if (F.bUnderground)
		{
			BuildUnderground(Job);
		}
		else
		{
			BuildSurface(Job);
		}
	}
}

struct FAstrosolMinimapState
{
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	TSharedPtr<FAstrosolMoonGeneratorInstance, ESPMode::ThreadSafe> Generator;
	TSharedPtr<AstrosolMinimap::FJob, ESPMode::ThreadSafe> Job;
	TMap<FIntPoint, AstrosolMinimap::FEditTile> Edits;
	AstrosolMinimap::FField Field;
	FVector BuiltAt = FVector::ZeroVector;
	double EditedAt = -1.0;
	int32 Step = 1;
	float HoleM = 8.0f;
	bool bBuilt = false;
	bool bBuiltFixed = false;
};

UAstrosolMinimapSubsystem* UAstrosolMinimapSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAstrosolMinimapSubsystem>() : nullptr;
}

bool UAstrosolMinimapSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAstrosolMinimapSubsystem::Deinitialize()
{
	if (State.IsValid() && State->Job.IsValid())
	{
		State->Job->bCancel = true;
		State->Job->Task.Wait();
	}
	State.Reset();
	bHasImage = false;
	bDisabled = true;
	Super::Deinitialize();
}

bool UAstrosolMinimapSubsystem::Start()
{
	using namespace AstrosolMinimap;
	AVoxelWorld* Voxels = nullptr;
	for (TActorIterator<AVoxelWorld> It(GetWorld()); It; ++It)
	{
		Voxels = *It;
		break;
	}
	if (!Voxels || !Voxels->IsCreated())
	{
		return false;
	}
	const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = Voxels->GetData().Generator;
	if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
	{
		AstrosolLogFailure(TEXT("AstrosolMinimap generator"), TEXT("UAstrosolMinimapSubsystem::Start"), TEXT("The voxel world has no moon generator, so the minimap stays off"));
		bDisabled = true;
		return false;
	}
	Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	if (!Texture)
	{
		AstrosolLogFailure(TEXT("AstrosolMinimap texture"), TEXT("UAstrosolMinimapSubsystem::Start"), TEXT("Could not create the minimap texture"));
		bDisabled = true;
		return false;
	}
	Texture->SRGB = true;
	Texture->Filter = TF_Bilinear;
	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;
	Texture->NeverStream = true;
	Texture->LODGroup = TEXTUREGROUP_UI;
	Texture->UpdateResource();
	Brush.SetResourceObject(Texture);
	Brush.ImageSize = FVector2D(Size, Size);
	Brush.DrawAs = ESlateBrushDrawType::Image;

	RangeM = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("minimap_range_m"), 60.0f), 10.0f, 300.0f);
	ShadeM = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("minimap_shade_m"), 15.0f), 1.0f, 500.0f);
	State = MakeShared<FAstrosolMinimapState>();
	State->VoxelWorld = Voxels;
	State->Generator = StaticCastSharedRef<FAstrosolMoonGeneratorInstance>(Instance);
	State->HoleM = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("minimap_hole_depth_m"), 8.0f), 1.0f, 100.0f);
	// The image must cover the corners of a wide view at any rotation, plus the slack before a rebuild.
	State->Step = FMath::Max(FMath::CeilToInt32((RangeM * 1.9f + RebuildAfterM) * 2.0f / Size), 1);
	return true;
}

void UAstrosolMinimapSubsystem::NotifyTerrainEdited(const FVector& WorldCm)
{
	using namespace AstrosolMinimap;
	if (bDisabled || (!State.IsValid() && !Start()) || !State->VoxelWorld.IsValid())
	{
		return;
	}
	const FVoxelVector L = State->VoxelWorld->GlobalToLocalFloat(WorldCm);
	const FIntPoint A = TileOf(FMath::FloorToInt32(L.X) - 2, FMath::FloorToInt32(L.Y) - 2);
	const FIntPoint B = TileOf(FMath::CeilToInt32(L.X) + 2, FMath::CeilToInt32(L.Y) + 2);
	for (int32 Y = A.Y; Y <= B.Y; ++Y)
	{
		for (int32 X = A.X; X <= B.X; ++X)
		{
			FEditTile* Tile = State->Edits.Find(FIntPoint(X, Y));
			if (!Tile)
			{
				Tile = &State->Edits.Add(FIntPoint(X, Y), FEditTile{ static_cast<float>(L.Z), static_cast<float>(L.Z) });
			}
			Tile->MinZ = FMath::Min(Tile->MinZ, static_cast<float>(L.Z));
			Tile->MaxZ = FMath::Max(Tile->MaxZ, static_cast<float>(L.Z));
		}
	}
	if (State->EditedAt < 0.0)
	{
		State->EditedAt = GetWorld()->GetTimeSeconds();
	}
}

bool UAstrosolMinimapSubsystem::Update(const FVector& FeetCm, bool bFixedGround)
{
	using namespace AstrosolMinimap;
	if (bDisabled || (!State.IsValid() && !Start()))
	{
		return false;
	}
	FAstrosolMinimapState& S = *State;
	AVoxelWorld* Voxels = S.VoxelWorld.Get();
	if (!Voxels || !Voxels->IsCreated())
	{
		return false;
	}
	const FVoxelVector L = Voxels->GlobalToLocalFloat(FeetCm);
	const FVector Feet(L.X, L.Y, L.Z);
	bool bChanged = false;

	if (S.Job.IsValid() && S.Job->Task.IsCompleted())
	{
		S.Field = MoveTemp(S.Job->Field);
		S.BuiltAt = S.Job->Feet;
		S.bBuiltFixed = S.Job->bFixedGround;
		S.bBuilt = true;
		S.Job.Reset();
		bUnderground = S.Field.bUnderground;
		const FVector Corner = Voxels->LocalToGlobalFloat(FVoxelVector(S.Field.Min.X - 0.5 * S.Field.Step, S.Field.Min.Y - 0.5 * S.Field.Step, 0.0));
		ImageMinCm = FVector2D(Corner.X, Corner.Y);
		ImageSideCm = static_cast<double>(Size) * S.Field.Step * Voxels->VoxelSize;
		Markers.Reset();
		for (TActorIterator<AAstrosolDropPod> It(GetWorld()); It; ++It)
		{
			Markers.Add({ FVector2D(It->GetActorLocation()), TEXT("POD") });
		}
		bChanged = true;
	}

	if (S.bBuilt && (bChanged || FMath::Abs(Feet.Z - ShadedAt) > ReshadeAfterM))
	{
		Shade(static_cast<float>(Feet.Z));
		bChanged = true;
	}

	if (!S.Job.IsValid())
	{
		const bool bEdited = S.EditedAt >= 0.0 && GetWorld()->GetTimeSeconds() - S.EditedAt > EditDelaySeconds;
		// On the surface a change in height may mean the player went underground.
		const float Climb = FMath::Abs(static_cast<float>(Feet.Z - S.BuiltAt.Z));
		if (!S.bBuilt || bEdited || bFixedGround != S.bBuiltFixed
			|| FVector::Dist2D(Feet, S.BuiltAt) > RebuildAfterM
			|| (!bFixedGround && Climb > CaveRebuildAfterM))
		{
			TSharedPtr<FJob, ESPMode::ThreadSafe> Job = MakeShared<FJob, ESPMode::ThreadSafe>();
			Job->Generator = S.Generator;
			Job->Data = Voxels->GetDataSharedPtr();
			Job->Feet = Feet;
			Job->bFixedGround = bFixedGround;
			Job->bWasUnderground = S.Field.bUnderground;
			Job->HoleM = S.HoleM;
			Job->Edits = S.Edits;
			Job->Field.Step = S.Step;
			S.EditedAt = -1.0;
			S.Job = Job;
			Job->Task = UE::Tasks::Launch(TEXT("AstrosolMinimap"), [Job]() { Build(*Job); }, UE::Tasks::ETaskPriority::BackgroundNormal);
		}
	}
	return bChanged;
}

void UAstrosolMinimapSubsystem::Shade(float RefZ)
{
	using namespace AstrosolMinimap;
	ShadedAt = RefZ;
	const TArray<float>& H = State->Field.Heights;
	TArray<FColor>* Pixels = new TArray<FColor>();
	Pixels->SetNumUninitialized(Size * Size);
	auto HeightOr = [&H](int32 X, int32 Y, float Fallback)
	{
		const float V = H[FMath::Clamp(Y, 0, Size - 1) * Size + FMath::Clamp(X, 0, Size - 1)];
		return V == Empty ? Fallback : V;
	};
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const float V = H[Y * Size + X];
			FColor& Out = (*Pixels)[Y * Size + X];
			if (V == Empty)
			{
				Out = FColor::Black;
				continue;
			}
			const float T = FMath::Clamp(FMath::Abs(V - RefZ) / ShadeM, 0.0f, 1.0f);
			// Faint relief keeps crater rims readable inside one shade.
			const float Slope = (HeightOr(X - 1, Y - 1, V) - HeightOr(X + 1, Y + 1, V)) / State->Field.Step;
			const float Relief = FMath::Clamp(0.9f - Slope * 0.12f, 0.7f, 1.1f);
			FLinearColor C = FMath::Lerp(Near, Far, FMath::Sqrt(T)) * Relief;
			C.A = 1.0f;
			Out = C.ToFColor(true);
		}
	}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Size, Size);
	Texture->UpdateTextureRegions(0, 1, Region, Size * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels->GetData()),
		[Pixels](uint8*, const FUpdateTextureRegion2D* Regions)
		{
			delete Pixels;
			delete Regions;
		});
	bHasImage = true;
}
