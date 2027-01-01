#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolPowerGrid.generated.h"

class AAstrosolMachine;
class AAstrosolCharacter;

/**
 * Links placed machines into grids and moves charge on the craft timer.
 * There is no per-frame tick.
 */
UCLASS()
class ASTROSOL_API UAstrosolPowerGrid : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void Register(AAstrosolMachine* Machine);
	void Unregister(AAstrosolMachine* Machine);

	/** True when this machine can spend Power for one craft or light step. */
	bool TryDraw(AAstrosolMachine* Machine, float Power);
	bool IsPowered(const AAstrosolMachine* Machine) const;
	/** True when the grid can cover this machine, even if it is idle. */
	bool HasSupply(const AAstrosolMachine* Machine) const;
	float GridGeneration(const AAstrosolMachine* Machine) const;
	float GridLoad(const AAstrosolMachine* Machine) const;
	float GridStorage(const AAstrosolMachine* Machine) const;
	int32 GridCables(const AAstrosolMachine* Machine) const;

	static UAstrosolPowerGrid* Get(const UObject* WorldContext);

private:
	void Step();
	void RebuildGrids();
	AAstrosolCharacter* FindPlayer() const;

	TArray<TWeakObjectPtr<AAstrosolMachine>> Machines;
	FTimerHandle StepTimer;
};
