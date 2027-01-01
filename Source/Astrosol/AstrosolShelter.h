#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Latest shade and cover reading used by survival. */
struct FAstrosolShelterSample
{
	float SunVisibility = 1.0f;
	float GiantVisibility = 1.0f;
	float Shelter = 0.0f;
	float DepthM = 0.0f;
	float UndergroundC = -50.0f;
	bool bReady = false;
};

/**
 * Shade, roof, shaft, and pit cover for heat and radiation.
 * Collision traces stay on the game thread. Voxel walks run on a worker.
 * Survival drives this from its 0.25 s timer. There is no per-frame tick.
 */
class FAstrosolShelter
{
public:
	FAstrosolShelter();
	~FAstrosolShelter();

	FAstrosolShelter(const FAstrosolShelter&) = delete;
	FAstrosolShelter& operator=(const FAstrosolShelter&) = delete;

	void Start(UWorld* World, AActor* Owner);
	void Stop();
	/** Apply a finished worker result and start a new sample when the player, lights, or time ask for one. */
	void UpdateFromSurvivalTimer();
	const FAstrosolShelterSample& GetSample() const { return Sample; }

private:
	struct FState;
	TSharedPtr<FState, ESPMode::ThreadSafe> State;
	FAstrosolShelterSample Sample;
};
