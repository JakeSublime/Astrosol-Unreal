#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AstrosolItemDefinition.generated.h"

/** One carried item. Consumables use UAstrosolConsumableDefinition. */
UCLASS(BlueprintType)
class ASTROSOL_API UAstrosolItemDefinition : public UPrimaryDataAsset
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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Model;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bPlaceable = false;

	/** Folder of static meshes shown in the right hand. Empty when the item is not held. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString HeldMeshes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float HeldSizeCm = 0.0f;

	/** Center of the model from the palm, in view axes: forward, right, up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FVector HeldOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bHasHeld = false;
};
