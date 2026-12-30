#include "AstrosolDevFlags.h"

namespace AstrosolDevFlags
{
	namespace
	{
		bool bInstantCraft = false;
		bool bInstantMine = false;
		bool bUnlimitedJet = false;
		int32 DevCrafterTier = 0;
		bool StatPaused[StatCount] = {};
	}

	void Reset()
	{
		bInstantCraft = false;
		bInstantMine = false;
		bUnlimitedJet = false;
		DevCrafterTier = 0;
		for (int32 Index = 0; Index < StatCount; ++Index)
		{
			StatPaused[Index] = false;
		}
	}

	bool InstantCraft()
	{
		return bInstantCraft;
	}

	void SetInstantCraft(bool bOn)
	{
		bInstantCraft = bOn;
	}

	bool InstantMine() { return bInstantMine; }
	void SetInstantMine(bool bOn) { bInstantMine = bOn; }
	bool UnlimitedJet() { return bUnlimitedJet; }
	void SetUnlimitedJet(bool bOn) { bUnlimitedJet = bOn; }
	int32 CrafterTier() { return DevCrafterTier; }
	void SetCrafterTier(int32 Tier) { DevCrafterTier = FMath::Clamp(Tier, 0, 4); }

	bool StatIsPaused(EAstrosolDevStat Stat)
	{
		const int32 Index = static_cast<int32>(Stat);
		return Index >= 0 && Index < StatCount && StatPaused[Index];
	}

	void SetStatPaused(EAstrosolDevStat Stat, bool bPaused)
	{
		const int32 Index = static_cast<int32>(Stat);
		if (Index >= 0 && Index < StatCount)
		{
			StatPaused[Index] = bPaused;
		}
	}

	bool AllStatsPaused()
	{
		for (int32 Index = 0; Index < StatCount; ++Index)
		{
			if (!StatPaused[Index])
			{
				return false;
			}
		}
		return true;
	}

	void PauseAllStats()
	{
		for (int32 Index = 0; Index < StatCount; ++Index)
		{
			StatPaused[Index] = true;
		}
	}

	void UnpauseAllStats()
	{
		for (int32 Index = 0; Index < StatCount; ++Index)
		{
			StatPaused[Index] = false;
		}
	}

	const TCHAR* StatKey(EAstrosolDevStat Stat)
	{
		switch (Stat)
		{
		case EAstrosolDevStat::Health: return TEXT("health");
		case EAstrosolDevStat::Hunger: return TEXT("hunger");
		case EAstrosolDevStat::Thirst: return TEXT("thirst");
		case EAstrosolDevStat::Oxygen: return TEXT("oxygen");
		case EAstrosolDevStat::SuitEnergy: return TEXT("suit_energy");
		case EAstrosolDevStat::SuitIntegrity: return TEXT("suit_integrity");
		case EAstrosolDevStat::Hydrogen: return TEXT("hydrogen");
		case EAstrosolDevStat::Temperature: return TEXT("temperature");
		case EAstrosolDevStat::Radiation: return TEXT("radiation");
		default: return TEXT("");
		}
	}

	const TCHAR* StatLabel(EAstrosolDevStat Stat)
	{
		switch (Stat)
		{
		case EAstrosolDevStat::Health: return TEXT("Health");
		case EAstrosolDevStat::Hunger: return TEXT("Hunger");
		case EAstrosolDevStat::Thirst: return TEXT("Thirst");
		case EAstrosolDevStat::Oxygen: return TEXT("Oxygen");
		case EAstrosolDevStat::SuitEnergy: return TEXT("Suit energy");
		case EAstrosolDevStat::SuitIntegrity: return TEXT("Suit integrity");
		case EAstrosolDevStat::Hydrogen: return TEXT("Hydrogen");
		case EAstrosolDevStat::Temperature: return TEXT("Temperature");
		case EAstrosolDevStat::Radiation: return TEXT("Radiation");
		default: return TEXT("");
		}
	}

	bool StatHasEmpty(EAstrosolDevStat Stat)
	{
		return Stat != EAstrosolDevStat::Temperature;
	}
}
