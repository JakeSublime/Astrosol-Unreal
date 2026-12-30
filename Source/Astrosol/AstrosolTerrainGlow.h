#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolTerrainGlow.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class UPrimitiveComponent;

/**
 * Soft spill from sunlit terrain, rocks, and boulders.
 * Owned by AAstrosolSkyRig and driven from its tick. Does not tick on its own.
 * Sky, dust, and the visor draw after this pass, so they stay in front of the glow.
 */
UCLASS()
class ASTROSOL_API UAstrosolTerrainGlowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolTerrainGlowComponent();

	/**
	 * Once per frame from AAstrosolSkyRig::Tick after the sunshade ease.
	 * SunAmount is the sun lamp fraction after eclipse. ShadeMul is 1 open and the shade factor down.
	 */
	void UpdateGlow(float SunAmount, float ShadeMul, const FVector& TowardSun);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ReadConfig();
	void EnsureMaterial();
	void BindExposure();
	void SetPassWeight(float Weight);
	void WriteParams(float Amount, float Aspect, const FVector& TowardSun, bool bFlashlightSkip);
	void DiscoverMaskedPrimitives();
	void UpdateUnderground();
	void TagPrimitive(UPrimitiveComponent* Prim);
	bool IsExcludedActor(const AActor* Actor) const;
	bool IsTranslucentOnly(const UPrimitiveComponent* Prim) const;
	float CurrentAspect() const;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GlowMid;

	UPROPERTY()
	TObjectPtr<UPostProcessComponent> Exposure;

	FTimerHandle MaskTimer;

	bool bEnabled = true;
	bool bPassOn = false;
	bool bLoggedMissingMaterial = false;
	bool bLoggedMissingExposure = false;
	bool bLoggedCustomDepth = false;
	bool bLoggedMissingHeights = false;
	bool bCameraUnderground = false;

	float Strength = 0.14f;
	float Spread = 0.008f;
	float Threshold = 1.15f;
	float ShadeFactor = 0.2f;
	float LastAmount = -1.0f;
	float LastAspect = -1.0f;
	float LastFlashlight = -1.0f;
	FVector LastTowardSun = FVector::ZeroVector;
};
