#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolSave.generated.h"

/**
 * Rolling autosave under temp/saves. One binary file, written on a timer after play starts.
 * Terrain edits use the voxel plugin's compressed save. The rest is packed beside it.
 */
UCLASS()
class ASTROSOL_API UAstrosolSaveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	static UAstrosolSaveSubsystem* Get(const UObject* WorldContext);
	static FString SavePath();
	static bool HasSaveFile();

	/** Starts the five-minute autosave. Call after New Game or Load Game. */
	void StartAutosave();
	void StopAutosave();

	bool SaveNow();
	bool LoadNow();

private:
	void OnAutosaveTimer();

	FTimerHandle AutosaveTimer;
	bool bSaving = false;
};
