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
	bool Has(EAstrosolItemId Id) const { return ModelIndexById.Contains(static_cast<uint16>(Id)); }
	/** Shows one model. None hides them all. */
	void Show(EAstrosolItemId Id);

private:
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> ModelRoots;

	TMap<uint16, int32> ModelIndexById;

	EAstrosolItemId Shown = EAstrosolItemId::None;
};
