#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

/** Groups of binds in Config/controls.cfg. An active group takes its keys from Play. */
enum class EAstrosolControlGroup : uint8 { Play, Wrist, Inventory };

namespace AstrosolControls
{
	/** Warns once about two actions in one group sharing a key. */
	void CheckConflicts();
	/** Keys bound in one group. */
	TSet<FKey> KeysOf(EAstrosolControlGroup Group);
	/** True when the wrist group is active and owns Key, so the play action must not run. */
	bool IsTaken(const FKey& Key);
	bool WristGroupUses(const FKey& Key);
	void SetWristGroupActive(bool bActive);
	/** True when launched with -AstrosolUiShots. */
	bool UiCaptureWanted();
	/** True when launched with -AstrosolMeteorShots, which mines two meteors, saves captures, and quits. */
	bool MeteorCheckWanted();
	void StartMeteorCheck(class AAstrosolCharacter* Player);
}
