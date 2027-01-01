#include "AstrosolRoom.h"

#include "Astrosol.h"
#include "AstrosolBuildCube.h"
#include "AstrosolCharacter.h"
#include "AstrosolConsumableDefinition.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolGameConfig.h"
#include "AstrosolItemContainer.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMachine.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolPowerGrid.h"
#include "AstrosolSkyRig.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolTerrainMaterials.h"
#include "AstrosolVoxelDefinition.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "VoxelContainers/VoxelStaticArray.h"
#include "VoxelMaterial.h"
#include "VoxelTools/VoxelDataTools.h"
#include "VoxelUtilities/VoxelMaterialUtilities.h"
#include "VoxelWorld.h"

namespace AstrosolRoom
{
	constexpr float StepSeconds = 0.25f;
	const FIntVector Neighbors[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};

	int32 MaxCells() { return FMath::Max(AstrosolGameConfig::GetInt(TEXT("room_max_cells"), 4096), 8); }
	float MaxReachM() { return FMath::Max(AstrosolGameConfig::GetFloat(TEXT("room_max_reach_m"), 32.0f), 2.0f); }
	int32 CellsPerStep() { return FMath::Max(AstrosolGameConfig::GetInt(TEXT("room_search_cells_per_step"), 104), 8); }
	float OxygenPerItem() { return FMath::Max(AstrosolGameConfig::GetFloat(TEXT("oxygen_m3_per_item"), 16.0f), 0.1f); }
	float FillM3PerSecond() { return FMath::Max(AstrosolGameConfig::GetFloat(TEXT("oxygenator_fill_m3_per_s"), 1.0f), 0.01f); }
	float LeakRate() { return FMath::Max(AstrosolGameConfig::GetFloat(TEXT("room_heat_leak_rate"), 0.08f), 0.0f); }
	float ThermalRate() { return FMath::Max(AstrosolGameConfig::GetFloat(TEXT("thermal_control_rate"), 8.0f), 0.0f); }
	float TargetC() { return AstrosolGameConfig::GetFloat(TEXT("room_target_c"), 21.0f); }
	float RockLeak() { return FMath::Max(AstrosolGameConfig::GetFloat(TEXT("rock_heat_leak"), 1.0f), 0.0f); }

	int32 IndexOnChannel(const FVoxelMaterial& Material, int32 Channel)
	{
		switch (Channel)
		{
		case 1: return Material.GetMultiIndex_Index1();
		case 2: return Material.GetMultiIndex_Index2();
		case 3: return Material.GetMultiIndex_Index3();
		default: return Material.GetMultiIndex_Index0();
		}
	}

	int32 DominantIndex(const FVoxelMaterial& Material)
	{
		const TVoxelStaticArray<float, 4> Strengths = FVoxelUtilities::GetMultiIndexStrengths(Material);
		int32 Best = 0;
		for (int32 Channel = 1; Channel < 4; ++Channel)
		{
			if (Strengths[Channel] > Strengths[Best])
			{
				Best = Channel;
			}
		}
		return IndexOnChannel(Material, Best);
	}
}

void UAstrosolRoomSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this, &UAstrosolRoomSubsystem::Step, AstrosolRoom::StepSeconds, true);
	}
}

void UAstrosolRoomSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	Super::Deinitialize();
}

UAstrosolRoomSubsystem* UAstrosolRoomSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAstrosolRoomSubsystem>() : nullptr;
}

void UAstrosolRoomSubsystem::RegisterCube(AAstrosolBuildCube* Cube)
{
	if (!Cube)
	{
		return;
	}
	Cubes.AddUnique(Cube);
	CubeByCell.Add(Cube->GetCell(), Cube);
	NotifyChanged();
}

void UAstrosolRoomSubsystem::UnregisterCube(AAstrosolBuildCube* Cube)
{
	if (!Cube)
	{
		return;
	}
	Cubes.RemoveAll([Cube](const TWeakObjectPtr<AAstrosolBuildCube>& Entry) { return Entry.Get() == Cube; });
	if (const TWeakObjectPtr<AAstrosolBuildCube>* Found = CubeByCell.Find(Cube->GetCell()))
	{
		if (Found->Get() == Cube)
		{
			CubeByCell.Remove(Cube->GetCell());
		}
	}
	NotifyChanged();
}

AAstrosolBuildCube* UAstrosolRoomSubsystem::FindCube(FIntVector Cell) const
{
	const TWeakObjectPtr<AAstrosolBuildCube>* Found = CubeByCell.Find(Cell);
	return Found ? Found->Get() : nullptr;
}

AAstrosolBuildCube* UAstrosolRoomSubsystem::FindCubeAtWorld(const FVector& WorldCm) const
{
	return FindCube(AAstrosolBuildCube::CellFromWorld(WorldCm));
}

bool UAstrosolRoomSubsystem::CellTaken(FIntVector Cell) const
{
	return FindCube(Cell) != nullptr;
}

void UAstrosolRoomSubsystem::NotifyChanged()
{
	bDirty = true;
}

void UAstrosolRoomSubsystem::NotifyMachine(AAstrosolMachine* Machine)
{
	if (Machine && (Machine->IsOxygenator() || Machine->IsThermal()))
	{
		NotifyChanged();
	}
}

AVoxelWorld* UAstrosolRoomSubsystem::FindVoxelWorld() const
{
	if (VoxelWorld.IsValid() && VoxelWorld->IsCreated())
	{
		return VoxelWorld.Get();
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

AAstrosolCharacter* UAstrosolRoomSubsystem::FindPlayer() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AAstrosolCharacter> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

FIntVector UAstrosolRoomSubsystem::VoxelOfWorld(const FVector& WorldCm) const
{
	if (AVoxelWorld* World = FindVoxelWorld())
	{
		return World->GlobalToLocal(WorldCm, EVoxelWorldCoordinatesRounding::RoundToNearest);
	}
	return AAstrosolBuildCube::CellFromWorld(WorldCm);
}

FVector UAstrosolRoomSubsystem::WorldOfVoxel(const FIntVector& Voxel) const
{
	if (AVoxelWorld* World = FindVoxelWorld())
	{
		return World->LocalToGlobal(Voxel);
	}
	return AAstrosolBuildCube::WorldFromCell(Voxel);
}

float UAstrosolRoomSubsystem::SurfaceHeightM(const FIntVector& Cell) const
{
	AVoxelWorld* World = FindVoxelWorld();
	if (!World || !World->IsCreated())
	{
		return 0.0f;
	}
	const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = World->GetData().Generator;
	if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
	{
		return 0.0f;
	}
	const TVoxelSharedRef<FAstrosolMoonGeneratorInstance> Generator = StaticCastSharedRef<FAstrosolMoonGeneratorInstance>(Instance);
	return Generator->SampleHeightUncached(static_cast<v_flt>(Cell.X), static_cast<v_flt>(Cell.Y));
}

bool UAstrosolRoomSubsystem::CellOpenToSky(const FIntVector& Cell) const
{
	return static_cast<float>(Cell.Z) >= SurfaceHeightM(Cell) - 0.25f;
}

float UAstrosolRoomSubsystem::UndergroundTempC(float DepthM) const
{
	const float Depths[4] = {
		AstrosolGameConfig::GetFloat(TEXT("underground_depth_m_0"), 0.0f),
		AstrosolGameConfig::GetFloat(TEXT("underground_depth_m_1"), 500.0f),
		AstrosolGameConfig::GetFloat(TEXT("underground_depth_m_2"), 1000.0f),
		AstrosolGameConfig::GetFloat(TEXT("underground_depth_m_3"), 2000.0f)
	};
	const float Temps[4] = {
		AstrosolGameConfig::GetFloat(TEXT("underground_c_0"), -50.0f),
		AstrosolGameConfig::GetFloat(TEXT("underground_c_1"), 30.0f),
		AstrosolGameConfig::GetFloat(TEXT("underground_c_2"), 75.0f),
		AstrosolGameConfig::GetFloat(TEXT("underground_c_3"), 225.0f)
	};
	if (DepthM <= Depths[0])
	{
		return Temps[0];
	}
	for (int32 Index = 1; Index < 4; ++Index)
	{
		if (DepthM <= Depths[Index])
		{
			const float Span = Depths[Index] - Depths[Index - 1];
			const float T = Span > KINDA_SMALL_NUMBER ? (DepthM - Depths[Index - 1]) / Span : 1.0f;
			return FMath::Lerp(Temps[Index - 1], Temps[Index], T);
		}
	}
	return Temps[3];
}

float UAstrosolRoomSubsystem::SurfaceRestC() const
{
	if (AAstrosolCharacter* Player = FindPlayer())
	{
		if (UAstrosolSurvivalComponent* Survival = Player->GetSurvival())
		{
			float TempC = -160.0f;
			float Rads = 0.0f;
			Survival->GetOutsideConditions(TempC, Rads);
			return TempC;
		}
	}
	UWorld* World = GetWorld();
	float Sun = 0.0f;
	if (World)
	{
		for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
		{
			Sun = It->GetSunLampFraction();
			break;
		}
	}
	return FMath::Lerp(
		AstrosolGameConfig::GetFloat(TEXT("night_c"), -160.0f),
		AstrosolGameConfig::GetFloat(TEXT("sunlit_c"), 170.0f),
		Sun);
}

void UAstrosolRoomSubsystem::SampleCell(const FIntVector& Cell, bool& bSolid, bool& bAirtight, float& HeatLeak, FName& Key) const
{
	bSolid = false;
	bAirtight = false;
	HeatLeak = AstrosolRoom::RockLeak();
	Key = NAME_None;

	if (AAstrosolBuildCube* Cube = FindCube(Cell))
	{
		if (Cube->IsPipe() || Cube->IsLadder())
		{
			return;
		}
		bSolid = Cube->BlocksRoom();
		bAirtight = Cube->IsAirtight();
		HeatLeak = Cube->GetHeatLeak();
		Key = AstrosolItems::PieceKey(Cube->GetItemId());
		if (Cube->IsDoor() && Cube->IsOpen())
		{
			bSolid = false;
			bAirtight = false;
		}
		return;
	}

	AVoxelWorld* World = FindVoxelWorld();
	if (!World || !World->IsCreated())
	{
		return;
	}

	float Density = 1.0f;
	UVoxelDataTools::GetValue(Density, World, Cell);
	if (Density > 0.0f)
	{
		return;
	}

	bSolid = true;
	FVoxelMaterial Material;
	UVoxelDataTools::GetMaterial(Material, World, Cell);
	int32 Index = 0;
	if (World->MaterialConfig == EVoxelMaterialConfig::MultiIndex)
	{
		Index = AstrosolRoom::DominantIndex(Material);
	}
	else if (World->MaterialConfig == EVoxelMaterialConfig::SingleIndex)
	{
		Index = Material.GetSingleIndex();
	}
	Key = AstrosolTerrainMaterials::Get().KeyFor(Index);
	const UAstrosolVoxelDefinition* Voxel = UAstrosolContentRegistry::Get()
		? UAstrosolContentRegistry::Get()->FindVoxel(Key)
		: nullptr;
	if (Voxel)
	{
		bAirtight = Voxel->bAirtight;
		HeatLeak = Voxel->HeatLeak;
	}
	else
	{
		bAirtight = Key != FName(TEXT("astrosol:regolith"));
		HeatLeak = AstrosolRoom::RockLeak();
	}
}

void UAstrosolRoomSubsystem::RebuildSearches()
{
	TMap<AAstrosolMachine*, FAstrosolRoom> Previous;
	for (FAstrosolRoom& Room : Rooms)
	{
		if (AAstrosolMachine* Owner = Room.Owner.Get())
		{
			Previous.Add(Owner, Room);
		}
	}

	Searches.Reset();
	Rooms.Reset();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AAstrosolMachine> It(World); It; ++It)
	{
		AAstrosolMachine* Machine = *It;
		if (!Machine || !Machine->IsOxygenator())
		{
			continue;
		}

		FSearch Search;
		Search.Oxygenator = Machine;
		Search.Origin = VoxelOfWorld(Machine->GetActorLocation());
		bool bSolid = false;
		bool bAirtight = false;
		float Leak = 1.0f;
		FName Key;
		SampleCell(Search.Origin, bSolid, bAirtight, Leak, Key);
		FIntVector Start = Search.Origin;
		if (bSolid)
		{
			bool bFoundAir = false;
			for (const FIntVector& Offset : AstrosolRoom::Neighbors)
			{
				const FIntVector Next = Search.Origin + Offset;
				SampleCell(Next, bSolid, bAirtight, Leak, Key);
				if (!bSolid)
				{
					Start = Next;
					bFoundAir = true;
					break;
				}
			}
			if (!bFoundAir)
			{
				FAstrosolRoom Room;
				Room.Id = NextRoomId++;
				Room.Owner = Machine;
				Room.State = EAstrosolRoomState::Open;
				Room.Reason = TEXT("The oxygenator is buried in solid ground.");
				Rooms.Add(Room);
				continue;
			}
		}

		Search.Queue.Add(Start);
		Search.Seen.Add(Start);
		Searches.Add(MoveTemp(Search));

		FAstrosolRoom Room;
		Room.Id = NextRoomId++;
		Room.Owner = Machine;
		Room.State = EAstrosolRoomState::Searching;
		Room.Reason = TEXT("Searching.");
		if (const FAstrosolRoom* Old = Previous.Find(Machine))
		{
			Room.OxygenM3 = Old->OxygenM3;
			Room.OxygenBankM3 = Old->OxygenBankM3;
			Room.TempC = Old->TempC;
		}
		Rooms.Add(Room);
	}
	bDirty = false;
}

void UAstrosolRoomSubsystem::StepSearch(FSearch& Search, int32 Budget)
{
	if (Search.bFailed)
	{
		return;
	}

	const float Reach = AstrosolRoom::MaxReachM();
	const int32 MaxCells = AstrosolRoom::MaxCells();
	const float FaceM2 = 1.0f;

	while (Budget-- > 0 && Search.Queue.Num() > 0)
	{
		const FIntVector Cell = Search.Queue.Pop(EAllowShrinking::No);
		Search.Cells.Add(Cell);
		Search.DepthSum += FMath::Max(0.0f, SurfaceHeightM(Cell) - static_cast<float>(Cell.Z));

		if (Search.Cells.Num() > MaxCells)
		{
			Search.bFailed = true;
			Search.FailReason = TEXT("The space holds more than 4096 air cells.");
			return;
		}
		if (CellOpenToSky(Cell))
		{
			Search.bFailed = true;
			Search.FailReason = TEXT("The space reaches open air.");
			return;
		}

		for (const FIntVector& Offset : AstrosolRoom::Neighbors)
		{
			const FIntVector Next = Cell + Offset;
			const int32 Dist = FMath::Max3(
				FMath::Abs(Next.X - Search.Origin.X),
				FMath::Abs(Next.Y - Search.Origin.Y),
				FMath::Abs(Next.Z - Search.Origin.Z));
			if (static_cast<float>(Dist) > Reach)
			{
				Search.bFailed = true;
				Search.FailReason = TEXT("The space runs farther than 32 m from the oxygenator.");
				return;
			}

			bool bSolid = false;
			bool bAirtight = false;
			float Leak = 1.0f;
			FName Key;
			SampleCell(Next, bSolid, bAirtight, Leak, Key);
			if (bSolid)
			{
				Search.SurfaceM2 += FaceM2;
				Search.LeakSum += Leak;
				if (!bAirtight)
				{
					Search.bFailed = true;
					if (Key == FName(TEXT("astrosol:regolith")))
					{
						Search.FailReason = TEXT("Regolith does not seal.");
					}
					else if (AAstrosolBuildCube* Cube = FindCube(Next))
					{
						Search.FailReason = Cube->IsDoor()
							? TEXT("The door is open.")
							: TEXT("A building cube is not airtight.");
					}
					else
					{
						Search.FailReason = TEXT("A wall material is not airtight.");
					}
					return;
				}
				continue;
			}

			if (AAstrosolBuildCube* Cube = FindCube(Next))
			{
				if (Cube->IsDoor() && Cube->IsOpen())
				{
					Search.bFailed = true;
					Search.FailReason = TEXT("The door is open.");
					return;
				}
			}

			if (!Search.Seen.Contains(Next))
			{
				Search.Seen.Add(Next);
				Search.Queue.Add(Next);
			}
		}
	}
}

void UAstrosolRoomSubsystem::FinishSearch(FSearch& Search)
{
	FAstrosolRoom* Room = nullptr;
	for (FAstrosolRoom& Entry : Rooms)
	{
		if (Entry.Owner.Get() == Search.Oxygenator.Get())
		{
			Room = &Entry;
			break;
		}
	}
	if (!Room)
	{
		return;
	}

	if (Search.bFailed)
	{
		Room->State = EAstrosolRoomState::Open;
		Room->Reason = Search.FailReason;
		Room->Cells.Reset();
		Room->CellCount = Search.Cells.Num();
		Room->VolumeM3 = static_cast<float>(Search.Cells.Num());
		Room->SurfaceM2 = Search.SurfaceM2;
		Room->LeakSum = Search.LeakSum;
		Room->OxygenM3 = 0.0f;
		return;
	}

	if (Search.Queue.Num() > 0)
	{
		Room->State = EAstrosolRoomState::Searching;
		Room->Reason = TEXT("Searching.");
		Room->CellCount = Search.Cells.Num();
		return;
	}

	Room->State = EAstrosolRoomState::Enclosed;
	Room->Reason = TEXT("Enclosed space.");
	Room->Cells = Search.Cells;
	Room->CellCount = Search.Cells.Num();
	Room->VolumeM3 = static_cast<float>(Search.Cells.Num());
	Room->SurfaceM2 = Search.SurfaceM2;
	Room->LeakSum = Search.LeakSum;
	Room->DepthM = Search.Cells.Num() > 0 ? Search.DepthSum / static_cast<float>(Search.Cells.Num()) : 0.0f;
	Room->RestC = Room->DepthM > 2.0f ? UndergroundTempC(Room->DepthM) : SurfaceRestC();
	if (Room->TempC == -50.0f && Room->OxygenM3 <= 0.0f)
	{
		Room->TempC = Room->RestC;
	}
}

bool UAstrosolRoomSubsystem::TakeOxygenItem(AAstrosolMachine* Oxygenator)
{
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	if (!Oxygenator || !Content)
	{
		return false;
	}
	const EAstrosolItemId OxygenId = Content->ItemIdForKey(FName(TEXT("oxygen")));
	auto TakeFrom = [OxygenId](AAstrosolMachine* Machine) -> bool
	{
		if (!Machine || !Machine->GetFuel())
		{
			return false;
		}
		TArray<FAstrosolItemStack>& Slots = Machine->GetFuel()->EditSlots();
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index].Id == OxygenId && Slots[Index].Count > 0)
			{
				AstrosolStacks::Take(Slots, Index, 1);
				return true;
			}
		}
		return false;
	};

	if (TakeFrom(Oxygenator))
	{
		return true;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	TArray<FIntVector> Queue;
	TSet<FIntVector> Seen;
	const FIntVector Origin = AAstrosolBuildCube::CellFromWorld(Oxygenator->GetActorLocation());
	Queue.Add(Origin);
	Seen.Add(Origin);
	static const FIntVector Offsets[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};
	while (Queue.Num() > 0)
	{
		const FIntVector Cell = Queue.Pop(EAllowShrinking::No);
		for (const FIntVector& Offset : Offsets)
		{
			const FIntVector Next = Cell + Offset;
			if (Seen.Contains(Next))
			{
				continue;
			}
			Seen.Add(Next);
			if (AAstrosolBuildCube* Cube = FindCube(Next))
			{
				if (Cube->IsPipe())
				{
					Queue.Add(Next);
				}
			}
			for (TActorIterator<AAstrosolMachine> It(World); It; ++It)
			{
				AAstrosolMachine* Tank = *It;
				if (!Tank || !Tank->IsTank())
				{
					continue;
				}
				if (AAstrosolBuildCube::CellFromWorld(Tank->GetActorLocation()) == Next && TakeFrom(Tank))
				{
					return true;
				}
			}
		}
	}
	return false;
}

void UAstrosolRoomSubsystem::StepAtmosphere(float Dt)
{
	AAstrosolCharacter* Player = FindPlayer();
	UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(this);

	for (FAstrosolRoom& Room : Rooms)
	{
		if (Room.State != EAstrosolRoomState::Enclosed)
		{
			Room.OxygenM3 = 0.0f;
			continue;
		}

		Room.RestC = Room.DepthM > 2.0f ? UndergroundTempC(Room.DepthM) : SurfaceRestC();
		const float Volume = FMath::Max(Room.VolumeM3, 1.0f);
		const float Leak = (Room.LeakSum / Volume) * AstrosolRoom::LeakRate();
		Room.TempC += (Room.RestC - Room.TempC) * FMath::Clamp(Leak * Dt, 0.0f, 1.0f);

		AAstrosolMachine* Owner = Room.Owner.Get();
		if (Owner && Grid && Grid->TryDraw(Owner, Owner->GetPowerDraw() * Dt))
		{
			Owner->SetPowered(true);
			if (Room.OxygenM3 + KINDA_SMALL_NUMBER < Room.VolumeM3)
			{
				float Left = AstrosolRoom::FillM3PerSecond() * Dt;
				while (Left > 0.0f && Room.OxygenM3 + KINDA_SMALL_NUMBER < Room.VolumeM3)
				{
					if (Room.OxygenBankM3 <= KINDA_SMALL_NUMBER)
					{
						if (!TakeOxygenItem(Owner))
						{
							break;
						}
						Room.OxygenBankM3 += AstrosolRoom::OxygenPerItem();
					}
					const float Put = FMath::Min3(Left, Room.OxygenBankM3, Room.VolumeM3 - Room.OxygenM3);
					Room.OxygenM3 += Put;
					Room.OxygenBankM3 -= Put;
					Left -= Put;
				}
			}
		}
		else if (Owner)
		{
			Owner->SetPowered(false);
		}

		UWorld* World = GetWorld();
		if (World)
		{
			for (TActorIterator<AAstrosolMachine> It(World); It; ++It)
			{
				AAstrosolMachine* Thermal = *It;
				if (!Thermal || !Thermal->IsThermal())
				{
					continue;
				}
				const FIntVector Cell = VoxelOfWorld(Thermal->GetActorLocation());
				if (!Room.Cells.Contains(Cell) && !Room.Cells.Contains(Cell + FIntVector(0, 0, 1)))
				{
					continue;
				}
				if (Grid && Grid->TryDraw(Thermal, Thermal->GetPowerDraw() * Dt))
				{
					Thermal->SetPowered(true);
					const float Step = (AstrosolRoom::ThermalRate() / Volume) * Dt;
					if (Room.TempC < AstrosolRoom::TargetC())
					{
						Room.TempC = FMath::Min(AstrosolRoom::TargetC(), Room.TempC + Step);
					}
					else
					{
						Room.TempC = FMath::Max(AstrosolRoom::TargetC(), Room.TempC - Step);
					}
				}
				else
				{
					Thermal->SetPowered(false);
				}
			}
		}

		if (Player && PlayerBreathesRoomAir(Player) && FindRoomAtWorld(Player->GetActorLocation()) == &Room)
		{
			Room.OxygenM3 = FMath::Max(0.0f, Room.OxygenM3 - PlayerRoomOxygenM3PerSecond(Player) * Dt);
		}
	}
}

void UAstrosolRoomSubsystem::Step()
{
	if (!FindVoxelWorld())
	{
		return;
	}
	VoxelWorld = FindVoxelWorld();

	if (bDirty)
	{
		RebuildSearches();
	}

	const int32 Budget = AstrosolRoom::CellsPerStep();
	for (FSearch& Search : Searches)
	{
		if (!Search.bFailed && Search.Queue.Num() > 0)
		{
			StepSearch(Search, Budget);
		}
		FinishSearch(Search);
	}

	StepAtmosphere(AstrosolRoom::StepSeconds);
}

const FAstrosolRoom* UAstrosolRoomSubsystem::FindRoomForMachine(const AAstrosolMachine* Machine) const
{
	if (!Machine)
	{
		return nullptr;
	}
	for (const FAstrosolRoom& Room : Rooms)
	{
		if (Room.Owner.Get() == Machine)
		{
			return &Room;
		}
	}
	const FIntVector Cell = VoxelOfWorld(Machine->GetActorLocation());
	for (const FAstrosolRoom& Room : Rooms)
	{
		if (Room.Cells.Contains(Cell))
		{
			return &Room;
		}
	}
	return nullptr;
}

const FAstrosolRoom* UAstrosolRoomSubsystem::FindRoomAtWorld(const FVector& WorldCm) const
{
	const FIntVector Cell = VoxelOfWorld(WorldCm);
	for (const FAstrosolRoom& Room : Rooms)
	{
		if (Room.State == EAstrosolRoomState::Enclosed && Room.Cells.Contains(Cell))
		{
			return &Room;
		}
	}
	return nullptr;
}

bool UAstrosolRoomSubsystem::PlayerBreathesRoomAir(const AAstrosolCharacter* Player) const
{
	if (!Player)
	{
		return false;
	}
	const FAstrosolRoom* Room = FindRoomAtWorld(Player->GetActorLocation());
	return Room && Room->OxygenM3 > KINDA_SMALL_NUMBER;
}

float UAstrosolRoomSubsystem::PlayerRoomOxygenM3PerSecond(const AAstrosolCharacter* Player) const
{
	float Drain = AstrosolGameConfig::GetFloat(TEXT("oxygen_drain"), 0.175f);
	if (Player && Player->IsSprinting())
	{
		Drain *= FMath::Max(AstrosolGameConfig::GetFloat(TEXT("sprint_drain_multiplier"), 1.5f), 1.0f);
	}
	if (Player && Player->GetSurvival() && Player->GetSurvival()->GetSuitIntegrity() < 20.0f)
	{
		Drain *= 2.0f;
	}
	float UseAmount = 40.0f;
	if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
	{
		if (const UAstrosolConsumableDefinition* Oxygen = Content->FindConsumable(FName(TEXT("astrosol:oxygen"))))
		{
			UseAmount = FMath::Max(Oxygen->RestoreAmount, 1.0f);
		}
	}
	return (Drain / UseAmount) * AstrosolRoom::OxygenPerItem();
}

FString UAstrosolRoomSubsystem::StatusText(const AAstrosolMachine* Machine) const
{
	const FAstrosolRoom* Room = FindRoomForMachine(Machine);
	if (!Room)
	{
		return TEXT("Searching.");
	}
	if (Room->State == EAstrosolRoomState::Searching)
	{
		return TEXT("Searching.");
	}
	if (Room->State == EAstrosolRoomState::Enclosed)
	{
		return TEXT("Enclosed space.");
	}
	return TEXT("Open space.");
}

FString UAstrosolRoomSubsystem::ReasonText(const AAstrosolMachine* Machine) const
{
	const FAstrosolRoom* Room = FindRoomForMachine(Machine);
	return Room ? Room->Reason : TEXT("Searching.");
}
