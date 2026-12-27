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
};
