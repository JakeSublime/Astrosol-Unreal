#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolMeteorChunk.generated.h"

class FAstrosolMeteorShape;
class UMaterialInterface;
class UProceduralMeshComponent;

/** What a chunk is cut from. The same record rebuilds it after a load. */
struct FAstrosolMeteorChunkRecord
{
	uint64 Key = 0;
	int32 Variant = 0;
	float Scale = 1.0f;
	int32 Piece = INDEX_NONE;
	/** 0 is the full chunk, 1 and 2 are its halves. */
	int32 Half = 0;
	FTransform Transform;
};

/**
 * A 2 m piece that came off a large meteor. It comes loose where it sits and falls.
 * Mining it breaks the half under the crosshair into small rocks. The other half stays.
 */
UCLASS()
class ASTROSOL_API AAstrosolMeteorChunk : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolMeteorChunk();

	void Setup(const FAstrosolMeteorChunkRecord& InRecord, const TSharedPtr<const FAstrosolMeteorShape, ESPMode::ThreadSafe>& InShape, UMaterialInterface* Material);
	/** Lets the chunk go where it sits. Gravity starts at once. Out and Aside are unused. */
	void Release(const FVector& Out, const FVector& Aside);

	float MineSeconds() const;
	/** Which half a world point is on, 1 or 2. */
	int32 HalfAt(const FVector& WorldPoint) const;
	/** Breaks the half at the point. Destroys the actor when nothing is left. */
	void Mine(const FVector& WorldPoint);

	FAstrosolMeteorChunkRecord GetRecord() const;
	FVector GetCenter() const;
	bool IsMoving() const;
	void Wake();

	/** Called a few times a second by the meteor field, not on the frame. */
	void UpdateNear(const APawn* Pawn);

	virtual void Tick(float DeltaSeconds) override;

private:
	void BuildBody();
	void StartFalling(const FVector& Velocity);

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Mesh;

	FAstrosolMeteorChunkRecord Record;
	TSharedPtr<const FAstrosolMeteorShape, ESPMode::ThreadSafe> Shape;
	FVector LocalCenter = FVector::ZeroVector;
	FVector SafeLocation = FVector::ZeroVector;
	float FallStarted = 0.0f;
	bool bPassesPlayer = false;
};
