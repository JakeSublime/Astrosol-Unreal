#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolCableRun.generated.h"

class UStaticMeshComponent;

/** One hung cable from tack to tack. One cable unit is one meter. */
UCLASS()
class ASTROSOL_API AAstrosolCableRun : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolCableRun();

	void Setup(const FVector& StartCm, const FVector& EndCm);
	void SetupTack(const FVector& AtCm);
	FVector GetStart() const { return StartCm; }
	FVector GetEnd() const { return EndCm; }
	float GetLengthM() const { return LengthM; }
	int32 GetUnits() const { return Units; }
	bool IsPreview() const { return bPreview; }

	static int32 UnitsForLengthCm(float LengthCm);

private:
	void AddMesh(UStaticMesh* MeshAsset, const FVector& Location, const FRotator& Rotation, const FVector& Scale);

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	FVector StartCm = FVector::ZeroVector;
	FVector EndCm = FVector::ZeroVector;
	float LengthM = 0.0f;
	int32 Units = 1;
	bool bPreview = false;
};
