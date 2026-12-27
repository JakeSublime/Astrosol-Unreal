#pragma once

#include "CoreMinimal.h"

/** Reads Config/game.cfg for the HUD version and the world seed. */
namespace AstrosolGameConfig
{
	/** Load the file and roll a seed when world_seed is 0. Call once at game load. */
	void LoadForGame();

	/** Version text for the HUD, always with a leading v. */
	FString GetDisplayVersion();

	/** Seed terrain uses for this load. Same seed rebuilds the same moon. */
	int32 GetWorldSeed();
}
