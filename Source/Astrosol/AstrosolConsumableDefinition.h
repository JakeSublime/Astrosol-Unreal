#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemDefinition.h"
#include "AstrosolConsumableDefinition.generated.h"

/** Item fields plus the hotbar use kind and restore amount. */
UCLASS(BlueprintType)
class ASTROSOL_API UAstrosolConsumableDefinition : public UAstrosolItemDefinition
{
	GENERATED_BODY()

public:
	/** oxygen, thirst, energy, hunger, health, or suit_integrity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName UseKind;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float RestoreAmount = 0.0f;
};
