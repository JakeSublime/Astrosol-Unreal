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

	/** Empty when this item is not a placed machine. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName MachineKind;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName MachineStation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	int32 MachineTier = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bSuitPlug = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float PowerDraw = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float PowerMake = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float BatteryCapacity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	int32 FuelSlots = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName FuelA;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName FuelB;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float FuelSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FVector MachineSizeCm = FVector(80.0f, 80.0f, 80.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FLinearColor MachineColor = FLinearColor(0.45f, 0.45f, 0.48f);

	/** Static mesh used when this machine is placed. Empty keeps the fallback cube. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString MachineMesh;

	/** Empty when this item is not a placed building cube or door. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FName BuildKind;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	bool bAirtight = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	float HeatLeak = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FVector BuildSizeCm = FVector(100.0f, 100.0f, 100.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FLinearColor BuildColor = FLinearColor(0.45f, 0.42f, 0.38f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Astrosol")
	FString BuildMesh;

	bool IsMachine() const { return !MachineKind.IsNone(); }
	bool IsBuild() const { return !BuildKind.IsNone(); }
};
