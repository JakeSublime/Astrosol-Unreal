#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"
#include "UObject/Object.h"
#include "AstrosolHeldItems.generated.h"

class USceneComponent;
class USkeletalMeshComponent;

/** Consumable models that sit in the suit's right hand. */
UCLASS()
class ASTROSOL_API UAstrosolHeldItems : public UObject
{
	GENERATED_BODY()

public:
	/** SocketInView is HandSocket_R relative to the eye in the hold_item pose. */
	void Build(USkeletalMeshComponent* Body, const FTransform& SocketInView);
	bool Has(EAstrosolItemId Id) const { return Models.Contains(Id); }
	/** Shows one model. None hides them all. */
	void Show(EAstrosolItemId Id);

private:
	UPROPERTY()
	TMap<EAstrosolItemId, TObjectPtr<USceneComponent>> Models;

	EAstrosolItemId Shown = EAstrosolItemId::None;
};
