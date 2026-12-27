#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AstrosolEquipmentDefinition.generated.h"

/** Suit, converter, or later upgrade. */
UCLASS(BlueprintType)
class ASTROSOL_API UAstrosolEquipmentDefinition : public UPrimaryDataAsset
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

	/** suit, tool, or upgrade. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName Slot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float ConverterMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float SuitInsulation = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float SuitRadiationResistance = 0.0f;
};
