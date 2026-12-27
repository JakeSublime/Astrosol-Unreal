#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolSkyRig.generated.h"

class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class UStaticMeshComponent;
class UTexture2D;

/**
 * Starfield sphere, art sun disc and corona, and the gas giant.
 * The sky follows the camera. The sun and stars share one 10 minute turn.
 * The giant rides an 11 minute orbit.
 */
UCLASS()
class ASTROSOL_API AAstrosolSkyRig : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolSkyRig();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	FVector GetSunDirection() const { return SunDirection; }
	FVector GetGiantDirection() const { return GiantDirection; }
	float GetSunLampFraction() const { return SunLampFraction; }
	float GetGiantLampFraction() const { return GiantLampFraction; }
	FString GetClockText() const;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> StarSphere;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> SunSurface;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> SunCorona;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> SunGlow;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> GiantCard;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> GiantRingsCard;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UDirectionalLightComponent> GiantLight;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UPostProcessComponent> Exposure;

	UPROPERTY(EditAnywhere, Category = "Astrosol")
	float DayLengthSeconds = 600.0f;

private:
	FVector SunDirection = FVector::ForwardVector;
	FVector GiantDirection = FVector::ForwardVector;
	float ElapsedSeconds = 0.0f;
	float GiantElapsedSeconds = 0.0f;
	float SunLookAmount = 0.0f;
	float SunVisibleFraction = 0.0f;
	float SunLampFraction = 0.0f;
	float GiantLampFraction = 0.0f;
	float SunCoverFactor = 1.0f;
	bool bLoggedMissingGiantMesh = false;
	bool bLoggedMissingGiantMaterial = false;
	bool bLoggedMissingGiantRingsMaterial = false;
	bool bLoggedMissingGiantLamp = false;
	bool bLoggedSunLampPriority = false;
	bool bLoggedGiantLampPriority = false;
	bool bLoggedMissingGlowMesh = false;
	bool bLoggedMissingGlowMaterial = false;
	bool bLoggedMissingGiantBrightness = false;
	bool bLoggedSunTrace = false;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GiantMaterialInstance;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SunGlowMaterialInstance;

	UPROPERTY()
	TObjectPtr<UTexture2D> SunGlowTexture;

	void EnsureSkyMeshes();
	void ApplySkyMaterials();
	void EnsureSunGlowTexture();
	void UpdateSky(float DeltaSeconds);
	void UpdateSunLook(float DeltaSeconds);
	void DriveSunGlare();
	float SunDiscVisibleFraction() const;
	void DriveSunLight();
	void DriveGiantLight();
	void HideAtmosphere();
	FVector CameraLocation() const;
	FVector CameraForward() const;
	float CurrentSunAngle() const;
	FVector CurrentSunDirection() const;
	FVector CurrentGiantDirection() const;
	float CurrentSunCoverFactor() const;
	float GiantPeriodSeconds() const;
	float GiantPlanetRadiusCm() const;
	void PlaceCard(UStaticMeshComponent* Card, const FVector& Camera, const FVector& Direction, float Distance, float WidthCm, float HeightCm) const;
	static FVector GodotDirToUnreal(float GodotX, float GodotY, float GodotZ);
	static float LampFraction(float ElevationDeg, float StartDeg, float FullDeg);
};
