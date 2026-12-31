#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AstrosolItemTypes.h"
#include "AstrosolRecipeDefinition.generated.h"

USTRUCT(BlueprintType)
struct FAstrosolRecipeAmount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName PieceKey;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	int32 Count = 0;
};

/** One crafting recipe. */
UCLASS(BlueprintType)
class ASTROSOL_API UAstrosolRecipeDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName PieceKey;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Title;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Blurb;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Picture;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName Station;

	/** Tab this recipe shows under in the crafter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString Category;

	/** Recipes sharing a group show as one recipe with alternative ways to make it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName Group;

	/** A disabled recipe stays loaded but no crafter offers it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	EAstrosolCraftTier Tier = EAstrosolCraftTier::Survival;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float Seconds = 0.0f;

	/** Display order within a tier. Lower numbers show first. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	int32 Order = 1000;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	TArray<FAstrosolRecipeAmount> Inputs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	TArray<FAstrosolRecipeAmount> Outputs;
};
