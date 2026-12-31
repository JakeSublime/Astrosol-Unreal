#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

/** Reads Config/*.cfg for play numbers, world seed, ores, and remappable binds. */
namespace AstrosolGameConfig
{
	/** Load every Config/*.cfg file and roll a seed when world_seed is 0. Call once at game load. */
	void LoadForGame();

	/** Version text for the HUD, always with a leading v. */
	FString GetDisplayVersion();

	/** Seed terrain uses for this load. Same seed rebuilds the same moon. */
	int32 GetWorldSeed();

	float GetFloat(const TCHAR* Key, float Fallback);
	int32 GetInt(const TCHAR* Key, int32 Fallback);
	FString GetString(const TCHAR* Key, const FString& Fallback);
	FLinearColor GetColor(const TCHAR* Key, const FLinearColor& Fallback);
	FKey GetBind(const TCHAR* Action, const FKey& Fallback);
	/** The player's saved choice, or mouse_sensitivity from Config/controls.cfg. */
	float GetMouseSensitivity();
	void SetMouseSensitivity(float Value);
	void SaveMouseSensitivity();
	constexpr float MouseSensitivityMin = 0.1f;
	constexpr float MouseSensitivityMax = 3.0f;

	/** Entries of one section, in the order they appear in that file. */
	void GetSection(const TCHAR* FileName, const TCHAR* Section, TArray<TPair<FString, FString>>& Out);
}
