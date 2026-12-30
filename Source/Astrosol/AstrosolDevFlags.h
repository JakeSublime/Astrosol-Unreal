#pragma once

#include "CoreMinimal.h"

/** Nine survival stats the cheat menu can pause, refill, empty, or set. */
enum class EAstrosolDevStat : uint8
{
	Health,
	Hunger,
	Thirst,
	Oxygen,
	SuitEnergy,
	SuitIntegrity,
	Hydrogen,
	Temperature,
	Radiation,
	Count
};

/**
 * Session cheat flags. Pause is per stat. Instant craft is a toggle.
 * There is no global freeze of every stat.
 */
namespace AstrosolDevFlags
{
	inline constexpr int32 StatCount = static_cast<int32>(EAstrosolDevStat::Count);

	void Reset();

	bool InstantCraft();
	void SetInstantCraft(bool bOn);

	bool InstantMine();
	void SetInstantMine(bool bOn);
	bool UnlimitedJet();
	void SetUnlimitedJet(bool bOn);
	/** Crafter tier the suit crafter uses, 0 to 4. */
	int32 CrafterTier();
	void SetCrafterTier(int32 Tier);

	bool StatIsPaused(EAstrosolDevStat Stat);
	void SetStatPaused(EAstrosolDevStat Stat, bool bPaused);
	bool AllStatsPaused();
	void PauseAllStats();
	void UnpauseAllStats();

	const TCHAR* StatKey(EAstrosolDevStat Stat);
	const TCHAR* StatLabel(EAstrosolDevStat Stat);
	bool StatHasEmpty(EAstrosolDevStat Stat);
}
