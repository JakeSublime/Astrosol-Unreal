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

	/** Seconds of jump jet burn in a full stamina bar. 0 means the suit has no jet. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float JetBurnSeconds = 0.0f;

	/** Upward push of the jump jet in m/s2, before gravity takes its share. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float JetThrust = 0.0f;

	/** Fastest climb the jump jet pushes to, in m/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float JetMaxClimbSpeed = 0.0f;

	/** Seconds of burn the hydrogen tank holds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float HydrogenTankSeconds = 0.0f;
};
