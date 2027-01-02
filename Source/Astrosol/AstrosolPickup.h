#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolItemTypes.h"
#include "AstrosolPickup.generated.h"

class UStaticMeshComponent;

/** One small world pickup, such as a sphalerite chip or a meteor fragment. */
UCLASS()
class ASTROSOL_API AAstrosolPickup : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolPickup();

	void Setup(EAstrosolItemId InItemId, const FString& MeshPath);
	EAstrosolItemId GetItemId() const { return ItemId; }

	/** Spawns a pickup at WorldCm. Basalt and breccia rocks use landscape meshes. MeshFolder holds SM_Drop* meshes for the other materials. */
	static AAstrosolPickup* SpawnAt(UWorld* World, const FVector& WorldCm, EAstrosolItemId ItemId, const FString& MeshFolder, int32 Variant);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	EAstrosolItemId ItemId = EAstrosolItemId::None;
};
