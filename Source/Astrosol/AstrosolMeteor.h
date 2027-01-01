#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"
#include "GameFramework/Actor.h"
#include "AstrosolMeteor.generated.h"

class FAstrosolMeteorShape;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Facts about a meteor kind. Variant is packed by AstrosolMeteorLayout. */
namespace AstrosolMeteorKind
{
	UStaticMesh* LoadMesh(int32 Variant);
	const TCHAR* DropFolder(EAstrosolItemId ItemId);
	EAstrosolItemId OwnDropId(int32 Variant);
	EAstrosolItemId ExtraDropId(int32 Variant);
	/** Seconds to mine one piece of a meteor, or one half of a fallen chunk. */
	float MineSeconds(int32 Variant);
	float DiameterM(int32 Variant, float Scale);
	/** Above 5 m the mined piece falls as a chunk. At 5 m or smaller it breaks into small rocks. */
	bool DropsChunks(int32 Variant, float Scale);
	float PieceSizeCm(int32 Variant, float Scale);
	/** Spawns the 2 to 6 small pickups of one broken piece. */
	void SpawnRocks(UWorld* World, int32 Variant, const FVector& At, float SpreadCm, const FVector& Velocity);
}

/**
 * One meteor sitting in the world. It shows the single art mesh until the first piece is
 * mined, then the remaining puzzle pieces as one mesh. UAstrosolMeteorField owns what was
 * mined, because this actor is destroyed and respawned as the player moves.
 */
UCLASS()
class ASTROSOL_API AAstrosolMeteor : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolMeteor();

	void Setup(uint64 InKey, float Scale, UStaticMesh* Mesh);
	/** Builds the next block of pieces, out of sight, so the first mine has nothing left to build. */
	void PrepareNext(const FAstrosolMeteorShape& Shape, const TSet<int32>& Removed);
	bool IsPrepared(const FAstrosolMeteorShape& Shape) const;
	void ForgetPieces();
	/** Swaps the single mesh for the pieces. */
	void ShowPieces();
	bool IsShowingPieces() const { return bShowingPieces; }
	void RedrawBlock(const FAstrosolMeteorShape& Shape, const TSet<int32>& Removed, int32 Block);
	/** Used for a mined meteor whose pieces are still being cut, so the old hole never closes. */
	void HideForNow();

	uint64 GetKey() const { return Key; }

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> WholeMesh;
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Blocks;

	uint64 Key = 0;
	bool bShowingPieces = false;
};
