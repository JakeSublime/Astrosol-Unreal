#pragma once

#include "CoreMinimal.h"
#include "AstrosolWorldLayout.h"

/** Landing settings read once from Config/drop_pod.cfg. Safe to copy to a worker. */
struct FAstrosolDropPodSite
{
	bool bEnabled = false;
	float SearchRadiusM = 12.0f;
	float ClearRadiusM = 6.0f;
	float YawDeg = 0.0f;

	/** Reads config and turns the pod's front away from the starting sun. Game thread only. */
	static FAstrosolDropPodSite Load();
};

namespace AstrosolDropPodLayout
{
	constexpr int32 CellSize = 64;

	FName LayerName();
	/** The one cell that holds the landing spot for this spawn center. */
	FIntPoint CellFor(const FVector2D& SpawnCenter);

	/**
	 * Adds the drop pod landing layer. Its one feature sits on the flattest ground near the
	 * spawn center, level, with +X facing out of the hatch. VoxelLocation is the pod origin.
	 */
	void RegisterLayers(const FAstrosolDropPodSite& Site, TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out);
}
