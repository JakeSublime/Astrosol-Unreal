#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMeteorChunk.h"
#include "AstrosolMeteorShape.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolMeteorField.generated.h"

class AAstrosolMeteor;
class FAstrosolTerrainCoverage;
struct FHitResult;

/** The one puzzle piece, or the one half of a fallen chunk, under the crosshair. */
struct FAstrosolMeteorTarget
{
	TWeakObjectPtr<AActor> Actor;
	uint64 Key = 0;
	/** Piece of the meteor, or the half of a chunk. INDEX_NONE while the pieces are being cut. */
	int32 Piece = INDEX_NONE;
	bool bChunk = false;

	bool IsValid() const { return Actor.IsValid(); }
	bool SameAs(const FAstrosolMeteorTarget& Other) const
	{
		return Actor == Other.Actor && (Piece == Other.Piece || Piece == INDEX_NONE || Other.Piece == INDEX_NONE);
	}
};

struct FAstrosolMeteorState
{
	int32 Variant = 0;
	float Scale = 1.0f;
	FTransform ToWorld;
	double GroundZ = 0.0;
	TWeakObjectPtr<AAstrosolMeteor> Actor;
	TSharedPtr<const FAstrosolMeteorShape, ESPMode::ThreadSafe> Shape;
	bool bCutting = false;
	TSet<int32> Removed;
	/** Pieces that touch the ground and so hold up the rest. */
	TSet<int32> Grounded;
	/** Pieces cut off from the ground, lowest first, waiting to drop. */
	TArray<int32> Loose;
};

struct FAstrosolMinedMeteor
{
	uint64 Key = 0;
	TArray<int32> Removed;
};

/**
 * Shows meteors from the shared world layout on built terrain, and owns what was mined.
 * A meteor is a solid 3D puzzle. Mining takes out the one aimed piece, which shows the
 * pieces behind it. Streaming runs on a 0.25 s timer, not on the frame.
 */
UCLASS()
class ASTROSOL_API UAstrosolMeteorField : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	static UAstrosolMeteorField* Get(const UObject* WorldContext);

	/** True when the hit is a meteor or a fallen chunk. */
	bool IsTarget(const FHitResult& Hit) const;
	/** Previous keeps the same piece near an unseen seam, so a small shake does not restart a mine. */
	FAstrosolMeteorTarget FindTarget(const FHitResult& Hit, const FAstrosolMeteorTarget& Previous);
	float MineSeconds(const FAstrosolMeteorTarget& Target) const;
	EAstrosolItemId DropId(const FAstrosolMeteorTarget& Target) const;
	/** False for the moment it takes to cut a meteor into pieces. */
	bool IsReady(const FAstrosolMeteorTarget& Target) const;
	bool Mine(const FAstrosolMeteorTarget& Target, const FVector& HitPoint, const FVector& LookDir);

	/** Lets resting chunks near a changed spot fall if their support is gone. */
	void WakeNear(const FVector& WorldPoint, float RadiusCm);

	void CopyForSave(TArray<FAstrosolMinedMeteor>& Mined, TArray<FAstrosolMeteorChunkRecord>& Chunks) const;
	void RestoreFromSave(const TArray<FAstrosolMinedMeteor>& Mined, const TArray<FAstrosolMeteorChunkRecord>& Chunks);

	const FAstrosolMeteorState* FindState(uint64 Key) const { return States.Find(Key); }
	double GetLastMineMs() const { return LastMineMs; }

private:
	void OnStreamTimer();
	void UpdateChunks(const APawn* Pawn);
	/** Cuts the meteor on a worker, or right now when bNow is set. */
	void RequestShape(uint64 Key, bool bNow);
	void OnShapeReady(uint64 Key, const TSharedRef<const FAstrosolMeteorShape, ESPMode::ThreadSafe>& Shape);
	/** Builds hidden pieces a little at a time, so getting close never hitches. */
	void OnPrepareTimer();
	void StartTimer(FTimerHandle& Timer, void (UAstrosolMeteorField::*Work)(), float Seconds);
	void FinishPrepare(uint64 Key, FAstrosolMeteorState& State);
	void Redraw(FAstrosolMeteorState& State, const TArray<int32>& Gone);
	void QueueLoosePieces(FAstrosolMeteorState& State) const;
	void OnLooseTimer();
	void ReleasePiece(uint64 Key, FAstrosolMeteorState& State, int32 Piece, bool bMined, const FVector& LookDir);
	/** The way out of the rock for a piece, toward its open sides. */
	FVector ExitDirection(const FAstrosolMeteorState& State, int32 Piece, const FVector& LookDir) const;
	AAstrosolMeteorChunk* SpawnChunk(const FAstrosolMeteorChunkRecord& Record, const TSharedPtr<const FAstrosolMeteorShape, ESPMode::ThreadSafe>& Shape);
	void RemoveWholeMeteor(uint64 Key);

	TMap<uint64, FAstrosolMeteorState> States;
	TArray<TWeakObjectPtr<AAstrosolMeteorChunk>> Chunks;
	TArray<FAstrosolMeteorChunkRecord> WaitingChunks;
	TSharedPtr<FAstrosolTerrainCoverage> Coverage;
	FTimerHandle StreamTimer;
	FTimerHandle LooseTimer;
	FTimerHandle PrepareTimer;
	double LastMineMs = 0.0;
};
