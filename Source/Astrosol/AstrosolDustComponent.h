#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolDustComponent.generated.h"

class AAstrosolSkyRig;
class FAstrosolDustMap;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMeshComponent;
class UTexture2D;
struct FAstrosolDustField;

/**
 * Airborne radiation dust over lit ground, and the motes that ride in it.
 * Owned by AAstrosolSkyRig and driven from its tick. Does not tick on its own.
 */
UCLASS()
class ASTROSOL_API UAstrosolDustComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolDustComponent();
	virtual ~UAstrosolDustComponent();

	/** Cheap lookup of the sky-rig dust component in this world. */
	static UAstrosolDustComponent* Get(const UObject* WorldContext);

	/**
	 * Once per frame from AAstrosolSkyRig::Tick after the lamps are driven.
	 * TowardSun and TowardGiant must already be ClampLightAim directions.
	 */
	void UpdateDust(
		const FVector& CameraCm,
		const FVector& TowardSun,
		const FVector& TowardGiant,
		float SunLampFraction,
		float GiantLampFraction,
		float DeltaSeconds);

	/** Records a dug or placed voxel so the dust map can follow the hole. */
	void NotifyTerrainEdited(const FVector& WorldCm);

	/**
	 * Sunshade cut for dust glow. 1 is open, terrain_glow_shade_factor when the shade is down.
	 * Called from the sky tick with the same eased shade as the glare.
	 */
	void SetGlowShade(float ShadeMul);

	/** Sum of the eased sun and giant dust strengths. */
	float GetSkyDustStrength() const;

	/**
	 * Dust at WorldCm from the installed maps: (sunExp * sun + giantExp * giant)
	 * times a linear falloff over dust_height_m. Zero more than about 1 m below ground.
	 */
	float GetDustStrengthAt(const FVector& WorldCm) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FWrittenVec
	{
		FLinearColor Value = FLinearColor(-1.0e9f, -1.0e9f, -1.0e9f, -1.0e9f);
		bool bSet = false;
	};

	void ReadConfig();
	void EnsureMeshes();
	void ApplyDustLook(UPrimitiveComponent* Mesh) const;
	void BuildMoteMesh();
	void EnsureMap(const FVector& CameraCm);
	void InstallFinishedMap();
	bool UploadMap(
		TObjectPtr<UTexture2D>& Texture,
		const TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe>& Field,
		const TCHAR* Name);
	void WriteSharedParams();
	void WriteGlowParams();
	void WriteFogInstallParams();
	void WriteChanged(UMaterialInstanceDynamic* Mid, FWrittenVec& Cache, const TCHAR* Name, const FLinearColor& Value);
	void WriteTexture(UMaterialInstanceDynamic* Mid, const TCHAR* Name, UTexture2D* Texture);
	void PlaceMeshes(const FVector& CameraCm);
	void SetMeshesVisible(bool bVisible);
	void EaseStrength(float& Current, float Target, float FullSwing, float DeltaSeconds);
	FLinearColor RectFromField(const FAstrosolDustField& Field) const;
	void RefreshFogBand();
	TSharedPtr<const struct FAstrosolTerrainHeights, ESPMode::ThreadSafe> TerrainHeights() const;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FogMesh;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> MoteMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FogMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MoteMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FogMid;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MoteMid;

	UPROPERTY()
	TObjectPtr<UTexture2D> NearTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> FarTexture;

	TSharedPtr<FAstrosolDustMap> DustMap;

	bool bEnabled = true;
	bool bFogReady = false;
	bool bMoteReady = false;
	bool bMapInited = false;
	bool bNearInstalled = false;
	bool bStartedAtFull = false;
	bool bFarInstalled = false;
	bool bMeshesVisible = false;
	bool bLoggedMissingFogMaterial = false;
	bool bLoggedMissingMoteMaterial = false;
	bool bLoggedMissingCube = false;
	bool bLoggedMissingFogMesh = false;
	bool bLoggedMissingMoteMesh = false;
	bool bLoggedMapUpload = false;
	bool bLoggedMissingMap = false;

	FVector DustRef = FVector(0.0, 0.0, 200000.0);
	FVector LastTowardSun = FVector::UpVector;
	FVector LastTowardGiant = FVector::UpVector;

	float SunEased = 0.0f;
	float GiantEased = 0.0f;
	float SunRads = 7.0f;
	float GiantRads = 2.3f;
	float SunScale = 1.0f;
	float GiantScale = 1.0f;
	float SunFullSwing = 0.0f;
	float GiantFullSwing = 0.0f;
	float MotesPerRad = 85.7f;
	float FadeSeconds = 10.0f;
	float ClockSeconds = 0.0f;
	float DustHeightM = 20.0f;
	float DustDensity = 0.002875f;
	float DustMaxOpacity = 0.97f;
	float DustNearSkipM = 0.42f;
	float NearMinHeightM = 0.0f;
	float NearMaxHeightM = 0.0f;
	float FarMinHeightM = 0.0f;
	float FarMaxHeightM = 0.0f;
	float MoteCount = 0.0f;
	float MoteAreaM = 48.0f;
	float MoteSizeM = 0.026f;
	float MoteLife = 3.2f;
	int32 MoteCap = 2400;

	FLinearColor DustColor = FLinearColor(0.549f, 0.522f, 0.478f, 1.0f);
	FLinearColor GiantTint = FLinearColor(0.86f, 1.0f, 0.92f, 0.3f);
	FLinearColor FogLook = FLinearColor(0.6f, 6.0f, 0.48f, 0.3f);
	FLinearColor FogMarch = FLinearColor(0.08f, 32.0f, 80.0f, 0.0f);
	FLinearColor MoteSpawn = FLinearColor(0.15f, 1.55f, 0.10f, 0.28f);
	FLinearColor MoteLook = FLinearColor(0.06f, 0.72f, 9.3f, 0.6f);
	FLinearColor NearRect = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
	FLinearColor FarRect = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
	FLinearColor FogBand = FLinearColor(0.0f, 0.0f, 0.97f, 0.42f);
	FLinearColor FogGlow = FLinearColor(0.10f, 1.0f, 0.0f, 0.0f);
	FLinearColor MoteGlow = FLinearColor(0.22f, 1.0f, 0.0f, 0.0f);
	float HazeGlow = 0.10f;
	float MoteHalo = 0.22f;
	float GlowShade = 1.0f;

	FWrittenVec FogDustRef;
	FWrittenVec FogNearRect;
	FWrittenVec FogFarRect;
	FWrittenVec FogDustStrength;
	FWrittenVec FogSunDir;
	FWrittenVec FogDustColor;
	FWrittenVec FogGiantTint;
	FWrittenVec FogFogBand;
	FWrittenVec FogFogLook;
	FWrittenVec FogFogMarch;
	FWrittenVec FogFogGlow;
	FWrittenVec MoteDustRef;
	FWrittenVec MoteNearRect;
	FWrittenVec MoteDustStrength;
	FWrittenVec MoteSunDir;
	FWrittenVec MoteDustColor;
	FWrittenVec MoteGiantTint;
	FWrittenVec MoteMoteParams;
	FWrittenVec MoteMoteSpawn;
	FWrittenVec MoteMoteLook;
	FWrittenVec MoteMoteGlow;
};
