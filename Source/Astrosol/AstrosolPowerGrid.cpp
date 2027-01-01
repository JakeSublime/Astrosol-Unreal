#include "AstrosolPowerGrid.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolCableRun.h"
#include "AstrosolMachine.h"
#include "AstrosolSurvivalComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace AstrosolPower
{
	constexpr float StepSeconds = 0.25f;

	float ConnectRangeCm()
	{
		return AstrosolGameConfig::GetFloat(TEXT("connect_range_m"), 8.0f) * 100.0f;
	}

	float CableRangeCm()
	{
		return AstrosolGameConfig::GetFloat(TEXT("cable_range_m"), 12.0f) * 100.0f;
	}

	float SuitMultiplier()
	{
		return AstrosolGameConfig::GetFloat(TEXT("suit_power_multiplier"), 2.0f);
	}

	float SolarMinSun()
	{
		return AstrosolGameConfig::GetFloat(TEXT("solar_min_sun"), 0.15f);
	}
}

void UAstrosolPowerGrid::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this, &UAstrosolPowerGrid::Step, AstrosolPower::StepSeconds, true);
	}
}

void UAstrosolPowerGrid::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	Machines.Reset();
	Super::Deinitialize();
}

UAstrosolPowerGrid* UAstrosolPowerGrid::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAstrosolPowerGrid>() : nullptr;
}

void UAstrosolPowerGrid::Register(AAstrosolMachine* Machine)
{
	if (Machine)
	{
		Machines.AddUnique(Machine);
	}
}

void UAstrosolPowerGrid::Unregister(AAstrosolMachine* Machine)
{
	Machines.RemoveAll([Machine](const TWeakObjectPtr<AAstrosolMachine>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Machine;
	});
}

AAstrosolCharacter* UAstrosolPowerGrid::FindPlayer() const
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

void UAstrosolPowerGrid::RebuildGrids()
{
	TArray<AAstrosolMachine*> Live;
	for (const TWeakObjectPtr<AAstrosolMachine>& Entry : Machines)
	{
		if (AAstrosolMachine* Machine = Entry.Get())
		{
			Live.Add(Machine);
			Machine->SetGridId(INDEX_NONE);
		}
	}

	int32 NextGrid = 0;
	const float Near = AstrosolPower::ConnectRangeCm();
	const float CableNear = AstrosolPower::CableRangeCm();
	for (int32 Start = 0; Start < Live.Num(); ++Start)
	{
		if (Live[Start]->GetGridId() != INDEX_NONE)
		{
			continue;
		}
		TArray<int32> Stack;
		Stack.Add(Start);
		Live[Start]->SetGridId(NextGrid);
		while (Stack.Num() > 0)
		{
			const int32 Index = Stack.Pop();
			AAstrosolMachine* From = Live[Index];
			for (int32 Other = 0; Other < Live.Num(); ++Other)
			{
				if (Live[Other]->GetGridId() != INDEX_NONE)
				{
					continue;
				}
				const float Limit = (From->IsCable() || Live[Other]->IsCable()) ? CableNear : Near;
				bool bLinked = FVector::Dist(From->GetActorLocation(), Live[Other]->GetActorLocation()) <= Limit;
				if (!bLinked)
				{
					UWorld* World = GetWorld();
					if (World)
					{
						for (TActorIterator<AAstrosolCableRun> It(World); It; ++It)
						{
							if (It->IsPreview())
							{
								continue;
							}
							const float NearEnd = 150.0f;
							const bool bFromRun = FVector::Dist(From->GetActorLocation(), It->GetStart()) <= NearEnd
								|| FVector::Dist(From->GetActorLocation(), It->GetEnd()) <= NearEnd;
							const bool bOtherRun = FVector::Dist(Live[Other]->GetActorLocation(), It->GetStart()) <= NearEnd
								|| FVector::Dist(Live[Other]->GetActorLocation(), It->GetEnd()) <= NearEnd;
							if (bFromRun && bOtherRun)
							{
								bLinked = true;
								break;
							}
						}
					}
				}
				if (bLinked)
				{
					Live[Other]->SetGridId(NextGrid);
					Stack.Add(Other);
				}
			}
		}
		++NextGrid;
	}
}

void UAstrosolPowerGrid::Step()
{
	RebuildGrids();

	TMap<int32, TArray<AAstrosolMachine*>> Grids;
	for (const TWeakObjectPtr<AAstrosolMachine>& Entry : Machines)
	{
		if (AAstrosolMachine* Machine = Entry.Get())
		{
			Grids.FindOrAdd(Machine->GetGridId()).Add(Machine);
		}
	}

	AAstrosolCharacter* Player = FindPlayer();
	const float Sun = (Player && Player->GetSurvival())
		? Player->GetSurvival()->GetShelterSample().SunVisibility
		: 0.0f;

	for (TPair<int32, TArray<AAstrosolMachine*>>& Pair : Grids)
	{
		float Generation = 0.0f;
		float Load = 0.0f;
		float Storage = 0.0f;
		float Capacity = 0.0f;
		for (AAstrosolMachine* Machine : Pair.Value)
		{
			if (Machine->IsGenerator() && Machine->TryBurnFuel())
			{
				Generation += Machine->GetPowerMake();
			}
			else if (Machine->IsSolar() && Sun >= AstrosolPower::SolarMinSun())
			{
				Generation += Machine->GetPowerMake() * Sun;
			}
			if (Machine->IsBattery())
			{
				Storage += Machine->GetCharge();
				Capacity += Machine->GetBatteryCapacity();
			}
			if (Machine->GetPowerDraw() > 0.0f && (Machine->IsCrafter() ? Machine->GetCraftQueue().Num() > 0 : true))
			{
				if (!Machine->IsCable() && !Machine->IsGenerator() && !Machine->IsSolar() && !Machine->IsBattery())
				{
					Load += Machine->GetPowerDraw();
				}
			}
		}

		float Available = Generation + Storage;
		for (AAstrosolMachine* Machine : Pair.Value)
		{
			const bool bWantsPower = Machine->GetPowerDraw() > 0.0f
				&& (Machine->IsCrafter() ? Machine->GetCraftQueue().Num() > 0 : Machine->IsLight());
			if (!bWantsPower)
			{
				Machine->SetPowered(Machine->IsGenerator() || Machine->IsSolar() || Machine->IsBattery() || Machine->IsCable());
				continue;
			}
			if (Available + KINDA_SMALL_NUMBER >= Machine->GetPowerDraw())
			{
				Available -= Machine->GetPowerDraw();
				Machine->SetPowered(true);
			}
			else
			{
				Machine->SetPowered(false);
			}
		}

		float Left = FMath::Max(0.0f, Generation - Load);
		float Need = FMath::Max(0.0f, Load - Generation);
		for (AAstrosolMachine* Machine : Pair.Value)
		{
			if (!Machine->IsBattery())
			{
				continue;
			}
			if (Need > 0.0f)
			{
				const float Take = FMath::Min(Need, Machine->GetCharge());
				Machine->SetCharge(Machine->GetCharge() - Take);
				Need -= Take;
			}
			else if (Left > 0.0f)
			{
				const float Room = Machine->GetBatteryCapacity() - Machine->GetCharge();
				const float Put = FMath::Min(Left, Room);
				Machine->SetCharge(Machine->GetCharge() + Put);
				Left -= Put;
			}
		}
	}
}

bool UAstrosolPowerGrid::TryDraw(AAstrosolMachine* Machine, float Power)
{
	if (!Machine || Power <= 0.0f)
	{
		return true;
	}
	if (HasSupply(Machine))
	{
		return true;
	}
	if (!Machine->HasSuitPlug() || !Machine->IsSuitPowerOn())
	{
		return false;
	}
	AAstrosolCharacter* Player = FindPlayer();
	if (!Player || !Player->GetSurvival() || !Player->GetInventory()
		|| Player->GetInventory()->GetOpenMachine() != Machine)
	{
		return false;
	}
	const float SuitCost = AstrosolGameConfig::GetFloat(TEXT("craft_energy_per_sec"), 0.1f)
		* AstrosolPower::SuitMultiplier()
		* AstrosolPower::StepSeconds;
	return Player->GetSurvival()->ConsumeSuitEnergy(SuitCost);
}

bool UAstrosolPowerGrid::HasSupply(const AAstrosolMachine* Machine) const
{
	if (!Machine)
	{
		return false;
	}
	const float Need = Machine->GetPowerDraw() > 0.0f ? Machine->GetPowerDraw() : 1.0f;
	return GridGeneration(Machine) + (GridStorage(Machine) > 0.0f ? Need : 0.0f) + KINDA_SMALL_NUMBER >= Need
		&& (GridGeneration(Machine) > 0.0f || GridStorage(Machine) > 0.0f);
}

bool UAstrosolPowerGrid::IsPowered(const AAstrosolMachine* Machine) const
{
	return Machine && Machine->IsPowered();
}

float UAstrosolPowerGrid::GridGeneration(const AAstrosolMachine* Machine) const
{
	if (!Machine)
	{
		return 0.0f;
	}
	float Sum = 0.0f;
	for (const TWeakObjectPtr<AAstrosolMachine>& Entry : Machines)
	{
		AAstrosolMachine* Other = Entry.Get();
		if (!Other || Other->GetGridId() != Machine->GetGridId())
		{
			continue;
		}
		if (Other->IsGenerator() && Other->GetBurnLeft() > 0.0f)
		{
			Sum += Other->GetPowerMake();
		}
		else if (Other->IsSolar() && Other->IsPowered())
		{
			Sum += Other->GetPowerMake();
		}
	}
	return Sum;
}

float UAstrosolPowerGrid::GridLoad(const AAstrosolMachine* Machine) const
{
	if (!Machine)
	{
		return 0.0f;
	}
	float Sum = 0.0f;
	for (const TWeakObjectPtr<AAstrosolMachine>& Entry : Machines)
	{
		AAstrosolMachine* Other = Entry.Get();
		if (Other && Other->GetGridId() == Machine->GetGridId() && Other->IsPowered() && Other->GetPowerDraw() > 0.0f)
		{
			Sum += Other->GetPowerDraw();
		}
	}
	return Sum;
}

float UAstrosolPowerGrid::GridStorage(const AAstrosolMachine* Machine) const
{
	if (!Machine)
	{
		return 0.0f;
	}
	float Charge = 0.0f;
	float Capacity = 0.0f;
	for (const TWeakObjectPtr<AAstrosolMachine>& Entry : Machines)
	{
		AAstrosolMachine* Other = Entry.Get();
		if (Other && Other->GetGridId() == Machine->GetGridId() && Other->IsBattery())
		{
			Charge += Other->GetCharge();
			Capacity += Other->GetBatteryCapacity();
		}
	}
	return Capacity > 0.0f ? (Charge / Capacity) * 100.0f : 0.0f;
}

int32 UAstrosolPowerGrid::GridCables(const AAstrosolMachine* Machine) const
{
	if (!Machine)
	{
		return 0;
	}
	int32 Count = 0;
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	for (TActorIterator<AAstrosolCableRun> It(World); It; ++It)
	{
		const float NearEnd = 150.0f;
		bool bTouchesGrid = false;
		for (const TWeakObjectPtr<AAstrosolMachine>& Entry : Machines)
		{
			AAstrosolMachine* Other = Entry.Get();
			if (!Other || Other->GetGridId() != Machine->GetGridId())
			{
				continue;
			}
			if (FVector::Dist(Other->GetActorLocation(), It->GetStart()) <= NearEnd
				|| FVector::Dist(Other->GetActorLocation(), It->GetEnd()) <= NearEnd)
			{
				bTouchesGrid = true;
				break;
			}
		}
		if (bTouchesGrid)
		{
			++Count;
		}
	}
	return Count;
}
