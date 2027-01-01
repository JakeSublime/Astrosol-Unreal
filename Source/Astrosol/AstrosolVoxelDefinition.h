#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AstrosolVoxelDefinition.generated.h"

/** One point on an ore depth curve, as stored on the voxel definition. */
USTRUCT(BlueprintType)
struct FAstrosolVoxelCurvePoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float Depth = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float Percent = 0.0f;
};

/** One terrain material. JSON pieces in assets/content/Voxels use this class. */
UCLASS(BlueprintType)
class ASTROSOL_API UAstrosolVoxelDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName PieceKey;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Blurb;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Picture;

	/** air, host, ore, ice, or bedrock. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName Kind;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bPlaceable = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float MineSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bRadioactive = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bVolatile = false;

	/** False when this ground cannot hold a sealed room. Regolith is not airtight. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bAirtight = true;

	/** How quickly a wall of this material lets the room return to its resting temperature. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float HeatLeak = 1.0f;

	/** Inventory piece granted when this voxel breaks. Empty when the voxel yields nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName YieldItem;

	/** Unreal path of the terrain material instance. Empty for air. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Material;

	/** Requested material slot, or INDEX_NONE when the loader assigns one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	int32 MaterialSlot = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bHasSpawn = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float SpawnMinDepth = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float SpawnMaxDepth = 0.0f;

	/** 1 is rarest, 10 is most common. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float SpawnRarity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	int32 SpawnSalt = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	int32 SpawnOrder = 1000;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	TArray<FAstrosolVoxelCurvePoint> SpawnCurve;
};
