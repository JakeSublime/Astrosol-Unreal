#pragma once

#include "CoreMinimal.h"
#include "AstrosolWorldLayout.h"

class IAstrosolCaveOpenings;
struct FAstrosolRockSettings;

/** Cave numbers read once from Config/caves.cfg. Safe to copy to a worker. */
struct FAstrosolCaveSettings
{
	bool bEnabled = false;
	float Density = 1.0f;
	float RoofM = 5.0f;
	float BedrockClearM = 6.0f;
	int32 CellSize = 96;
	int32 OpeningCellSize = 128;
	float BandHeightM = 56.0f;
	float SpawnClearM = 30.0f;
	float OpeningMaxDepthM = 60.0f;
	float RoughnessM = 1.0f;
	int32 LargeLod = 2;
	int32 MaxLod = 3;

	float TunnelWidthMin = 4.0f;
	float TunnelWidthMax = 8.0f;
	float TunnelLengthMin = 40.0f;
	float TunnelLengthMax = 140.0f;
	float TunnelChance = 0.7f;
	float TunnelForkChance = 0.5f;
	float ShaftChance = 0.05f;
	float SlopeGentleDeg = 15.0f;
	float SlopeSteepDeg = 35.0f;
	float SlopeSteepChance = 0.18f;

	float RavineWidthMin = 4.0f;
	float RavineWidthMax = 12.0f;
	float RavineLengthMin = 50.0f;
	float RavineLengthMax = 150.0f;
	float RavineDepthMin = 15.0f;
	float RavineDepthMax = 60.0f;
	float RavineChance = 0.04f;
	float RavineOpenChance = 0.22f;

	float CavernWidthMin = 20.0f;
	float CavernWidthMax = 60.0f;
	float CavernHeightMin = 8.0f;
	float CavernHeightMax = 20.0f;
	float CavernChance = 0.3f;
	float CavernOpenChance = 0.13f;
	int32 CavernLobesMin = 3;
	int32 CavernLobesMax = 6;
	float PillarChance = 0.55f;

	float OpeningSpacingM = 125.0f;

	static FAstrosolCaveSettings Load();
};

namespace AstrosolCaves
{
	FName NetworkLayerName();
	FName SurfaceLayerName();

	void RegisterLayers(
		const FAstrosolCaveSettings& Settings,
		const FAstrosolRockSettings& Rocks,
		TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out);
}
