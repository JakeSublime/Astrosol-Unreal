#include "AstrosolItemTypes.h"

#include "AstrosolContentRegistry.h"
#include "AstrosolGameConfig.h"

namespace AstrosolItems
{
	FName PieceKey(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->KeyForItemId(Id);
		}
		return NAME_None;
	}

	EAstrosolItemId ItemIdFromKey(FName Key)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->ItemIdForKey(Key);
		}
		return EAstrosolItemId::None;
	}

	const TCHAR* DisplayName(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->DisplayName(Id);
		}
		return TEXT("");
	}

	const TCHAR* Blurb(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->Blurb(Id);
		}
		return TEXT("");
	}

	const TCHAR* VoxelAlbedoPng(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->VoxelAlbedoPng(Id);
		}
		return TEXT("");
	}

	const TCHAR* IconPath(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->IconPath(Id);
		}
		return TEXT("");
	}

	bool IsConsumable(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->IsConsumable(Id);
		}
		return false;
	}

	bool IsPlaceable(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->IsPlaceable(Id);
		}
		return false;
	}

	bool CanEquipInConverterSlot(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->CanEquipInConverterSlot(Id);
		}
		return false;
	}

	float MineSeconds(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->MineSeconds(Id);
		}
		return 0.0f;
	}

	float ConverterMultiplier(EAstrosolItemId ToolId)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->ConverterMultiplier(ToolId);
		}
		return 1.0f;
	}

	void GetAllItems(TArray<EAstrosolItemId>& OutIds)
	{
		OutIds.Reset();
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			Content->GetAllItems(OutIds);
		}
	}

	float ConsumableRestore(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->ConsumableRestore(Id);
		}
		return 0.0f;
	}

	FName ConsumableUseKind(EAstrosolItemId Id)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->ConsumableUseKind(Id);
		}
		return NAME_None;
	}

	EAstrosolItemId YieldItemId(EAstrosolItemId VoxelId)
	{
		if (UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get())
		{
			return Content->YieldItemId(VoxelId);
		}
		return EAstrosolItemId::None;
	}

	float MineEnergyScaleFromConfig()
	{
		return AstrosolGameConfig::GetFloat(TEXT("mine_energy_scale"), MineEnergyScale);
	}

	float PlaceCooldownFromConfig()
	{
		return AstrosolGameConfig::GetFloat(TEXT("place_cooldown"), PlaceCooldownSeconds);
	}

	float MineReachCmFromConfig()
	{
		return AstrosolGameConfig::GetFloat(TEXT("mine_reach_m"), 6.0f) * 100.0f;
	}

	float CraftEnergyPerSecondFromConfig()
	{
		return AstrosolGameConfig::GetFloat(TEXT("craft_energy_per_sec"), CraftEnergyPerSecond);
	}

	float RetortEnergyPerSecondFromConfig()
	{
		return AstrosolGameConfig::GetFloat(TEXT("retort_energy_per_sec"), 0.25f);
	}

	float MineEnergyCost(EAstrosolItemId Id)
	{
		return MineSeconds(Id) * MineEnergyScaleFromConfig();
	}
}
