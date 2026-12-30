#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "AstrosolConverterBeam.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The matter converter's beam. One mesh whose material places and animates the core,
 * strands, motes, flares, and sparks on the GPU. The mining tick calls Show while the
 * beam is on and Release otherwise. The material is built by
 * assets/source/world_setup/converter_beam/build_beam.py.
 */
UCLASS()
class ASTROSOL_API UAstrosolConverterBeam : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Creates the beam on Owner. Null when its assets are missing. */
	static UAstrosolConverterBeam* Create(AActor* Owner);

	struct FShot
	{
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		FVector Eye = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		/** True pulls matter toward the converter. False pushes it out. */
		bool bTake = true;
		bool bHit = false;
		/** Share of the mine that is done, 0..1. It sets the size of the circle at the hit. */
		float Heat = 0.0f;
	};

	void Show(const FShot& Shot, float DeltaTime);
	/** Fades the beam out. Does nothing once it is hidden. */
	void Release(float DeltaTime);

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Glow;

	FShot Last;
	float Fade = 0.0f;
	float Reach = 0.0f;
	float Clock = 0.0f;
	float Brightness = 1.0f;
	float Width = 1.0f;
	float PulseSpeed = 110.0f;
	float LightStrength = 6.0f;
	float RingStartCm = 6.0f;
	float RingFullCm = 40.0f;
	bool bShown = false;

	void Apply();
	void SetShown(bool bInShown);
};
