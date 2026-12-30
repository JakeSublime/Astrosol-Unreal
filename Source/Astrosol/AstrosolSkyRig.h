#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolSkyRig.generated.h"

class UAstrosolDustComponent;
class UAstrosolTerrainGlowComponent;
class UAstrosolTerrainShadowComponent;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class UStaticMeshComponent;
class UTexture2D;
struct FCollisionQueryParams;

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
	/** Direction toward the sun when play starts, read from config. Game thread. */
	static FVector GetStartSunDirection();
	FVector GetGiantDirection() const { return GiantDirection; }
	float GetSunLampFraction() const { return SunLampFraction; }
	float GetGiantLampFraction() const { return GiantLampFraction; }
	float GetSunVisibleFraction() const { return SunVisibleFraction; }
	float GetSunCoverFactor() const { return SunCoverFactor; }
	FString GetClockText() const;
	/** Clock hours, 0 to 24. 6 is sunrise and 18 is sunset. */
	float GetClockHours() const;
	void SetClockHours(float Hours);
	float GetSkySpeed() const { return SkySpeedMultiplier; }
	void SetSkySpeed(float Multiplier);
	UAstrosolTerrainShadowComponent* GetTerrainShadow() const { return TerrainShadow; }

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

	UPROPERTY()
	TObjectPtr<UAstrosolTerrainShadowComponent> TerrainShadow;

	UPROPERTY()
	TObjectPtr<UAstrosolDustComponent> Dust;

	UPROPERTY()
	TObjectPtr<UAstrosolTerrainGlowComponent> TerrainGlow;

	UPROPERTY(EditAnywhere, Category = "Astrosol")
	float DayLengthSeconds = 600.0f;
	float SkySpeedMultiplier = 1.0f;

private:
	FVector SunDirection = FVector::ForwardVector;
	FVector GiantDirection = FVector::ForwardVector;
	float ElapsedSeconds = 0.0f;
	float GiantElapsedSeconds = 0.0f;
	float SunStartAngle = 0.0f;
	float GiantStartAngle = 0.0f;
	float SunLookAmount = 0.0f;
	float SunGrowAmount = 0.0f;
	float SunVisAmount = 0.0f;
	float SunVisibleFraction = 0.0f;
	float SunLampFraction = 0.0f;
	float GiantLampFraction = 0.0f;
	float SunCoverFactor = 1.0f;
	float SunshadeAmount = 0.0f;
	float SunGlarePeak = 1.0f;
	float SunGlareRayLength = 1.0f;
	float SunGlareExposureStops = 2.0f;
	float SunGlareShadeFactor = 0.2f;
	float SunGlareFadeOutside = 0.05f;
	float SunGlareFadeDistance = 0.15f;
	float SunGlareMinSize = 0.15f;
	float SunGlareSkyDim = 0.25f;
	float StarfieldBaseBrightness = 1.0f;
	float LastStarfieldBrightness = 1.0f;
	bool bStarfieldBrightnessWritten = false;
	bool bLoggedMissingGiantMesh = false;
	bool bLoggedMissingGiantMaterial = false;
	bool bLoggedMissingGiantRingsMaterial = false;
	bool bLoggedMissingGiantLamp = false;
	bool bLoggedSunLampPriority = false;
	bool bLoggedGiantLampPriority = false;
	bool bLoggedMissingGlowMesh = false;
	bool bLoggedMissingGlowMaterial = false;
	bool bLoggedMissingGiantBrightness = false;
	bool bLoggedMissingSunSurfaceBrightness = false;
	bool bLoggedMissingStarfieldInstance = false;
	bool bLoggedMissingStarfieldBrightness = false;
	bool bLoggedSunTrace = false;
	bool bLoggedMissingTerrainShadow = false;
	bool bLoggedMissingDust = false;
	bool bLoggedMissingTerrainGlow = false;
	bool bLoggedMissingSunLight = false;
	bool bLoggedMissingShadeSuit = false;
	mutable bool bLoggedSunRimWorld = false;
	mutable bool bLoggedSunRimDirection = false;
	mutable bool bLoggedSunRimAxes = false;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GiantMaterialInstance;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SunSurfaceMaterialInstance;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SunGlowMaterialInstance;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StarfieldMaterialInstance;

	UPROPERTY()
	TObjectPtr<UTexture2D> SunGlowTexture;

	void EnsureSkyMeshes();
	void ApplySkyMaterials();
	void EnsureSunGlowTexture();
	void UpdateSky(float DeltaSeconds);
	void UpdateSunLook(float DeltaSeconds);
	void DriveSunGlare();
	void DriveStarfieldBrightness(float BumpStops, float DimAmount);
	float SunDiscVisibleFraction() const;
	float SunDiscHorizonAreaFraction() const;
	bool ProjectSunScreen(FVector2D& OutScreen, int32& OutSizeX, int32& OutSizeY, float& OutInward) const;
	float SunGlareFade(float Inward) const;
	float SunGlareGrow(float Inward) const;
	bool SunInsideOutsideMargin() const;
	float CurrentSunshadeMultiplier(float DeltaSeconds);
	FVector ClampLightAim(const FVector& TowardLight) const;
	bool SunRayVisible(const FVector& Camera, const FVector& Target, const FCollisionQueryParams& Params) const;
	void DriveSunLight();
	void DriveGiantLight();
	void HideAtmosphere();
	FVector CameraLocation() const;
	FVector CameraForward() const;
	void ReadStartAngles();
	float CurrentSunAngle() const;
	void GiantOrbitAxes(FVector& OutU, FVector& OutV) const;
	FVector CurrentSunDirection() const;
	FVector CurrentGiantDirection() const;
	float CurrentSunCoverFactor() const;
	float GiantPeriodSeconds() const;
	float GiantPlanetRadiusCm() const;
	void PlaceCard(UStaticMeshComponent* Card, const FVector& Camera, const FVector& Direction, float Distance, float WidthCm, float HeightCm) const;
	static FVector GodotDirToUnreal(float GodotX, float GodotY, float GodotZ);
	static float LampFraction(float ElevationDeg, float StartDeg, float FullDeg);
};
