#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolSkyRig.generated.h"

class UPostProcessComponent;
class UStaticMeshComponent;

/**
 * Starfield sphere plus the art sun disc and corona.
 * The sky follows the camera, and the sun and stars share one 10 minute turn.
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
	FString GetClockText() const;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> StarSphere;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> SunSurface;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UStaticMeshComponent> SunCorona;

	UPROPERTY(VisibleAnywhere, Category = "Astrosol")
	TObjectPtr<UPostProcessComponent> Exposure;

	UPROPERTY(EditAnywhere, Category = "Astrosol")
	float DayLengthSeconds = 600.0f;

private:
	FVector SunDirection = FVector::ForwardVector;
	float ElapsedSeconds = 0.0f;
	float SunLookAmount = 0.0f;

	void EnsureSkyMeshes();
	void ApplySkyMaterials();
	void UpdateSky(float DeltaSeconds);
	void UpdateSunLook(float DeltaSeconds);
	void DriveSunLight();
	void HideAtmosphere();
	FVector CameraLocation() const;
	FVector CameraForward() const;
	float CurrentSunAngle() const;
	FVector CurrentSunDirection() const;
	void PlaceCard(UStaticMeshComponent* Card, const FVector& Camera, const FVector& Direction, float Distance, float WidthCm, float HeightCm) const;
	static FVector GodotDirToUnreal(float GodotX, float GodotY, float GodotZ);
	static float LampFraction(float ElevationDeg, float StartDeg, float FullDeg);
};
