#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AstrosolVoxelDefinition.generated.h"

/** One terrain material. Built-in pieces and later mods use this class. */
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

	/** Inventory piece granted when this voxel breaks. Empty when the voxel yields nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName YieldItem;
};
