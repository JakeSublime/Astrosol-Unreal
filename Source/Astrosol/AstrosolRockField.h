#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolItemTypes.h"
#include "AstrosolRockField.generated.h"

class AActor;
struct FHitResult;
struct FAstrosolRockFieldState;

/** What mining needs to know about one rock. */
struct FAstrosolRockInfo
{
	int32 Id = INDEX_NONE;
	bool bBoulder = false;
	bool bSmall = false;
	EAstrosolItemId DropId = EAstrosolItemId::None;
	/** Base seconds to mine, before the converter multiplier. */
	float MineSeconds = 1.0f;
	/** Fraction of the boulder in open air, 0..1. Always 1 for small rocks. */
	float Uncovered = 1.0f;
	/** Fraction that must be uncovered before mining. */
	float UncoveredNeeded = 0.8f;

	bool CanMine() const { return !bBoulder || Uncovered >= UncoveredNeeded; }
};

/**
 * Shows rocks and boulders from the shared world layout around the player.
 * Cells are built on background workers and streamed on a timer.
 * The field ticks only while rocks are falling.
 */
UCLASS()
class ASTROSOL_API UAstrosolRockField : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAstrosolRockField* Get(const UObject* WorldContext);

	/** Fills OutInfo when Hit struck a rock that can be targeted. Cheap to call every frame. */
	bool FindRock(const FHitResult& Hit, FAstrosolRockInfo& OutInfo);

	/** Removes the rock. A boulder drops small rocks from its top. False if the rock is gone or still too buried. */
	bool BreakRock(int32 Id);

	/** Call after terrain near WorldPoint was dug or filled. */
	void NotifyTerrainEdited(const FVector& WorldPoint);

	/** Actor that owns every rock mesh, or null. Useful for ignoring rocks in traces. */
	AActor* GetRockActor() const;

	void CopyBrokenDropKeys(TArray<uint64>& OutKeys) const;
	void CopyDroppedRocks(TArray<uint64>& OutKeys, TArray<int32>& OutShapes, TArray<float>& OutScales, TArray<FTransform>& OutTransforms) const;
	void RestoreBrokenDropKeys(const TArray<uint64>& Keys);
	void RestoreDroppedRocks(const TArray<uint64>& Keys, const TArray<int32>& Shapes, const TArray<float>& Scales, const TArray<FTransform>& Transforms);
	/** Hides rocks the layout already marked removed. */
	void ApplySavedRemovals();

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;

private:
	void OnStreamTimer();

	TSharedPtr<FAstrosolRockFieldState> State;
};
