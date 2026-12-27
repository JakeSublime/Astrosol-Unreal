#include "AstrosolSkyRig.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "AstrosolHudWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace AstrosolSky
{
	constexpr float SunDrawDistanceCm = 268000.0f;
	constexpr float SunDiscRadiusCm = 250000.0f * (16.0f / 480.0f) * 1.05f;
	constexpr float SunCoronaScale = 2.65f;
	constexpr float SunGlowScale = 4.0f;
	constexpr float SunGlowBrightness = 2.2f;
	constexpr float SunCoronaBehindCm = 2400.0f;
	constexpr float SunGlowBehindCm = 3600.0f;
	constexpr float StarSphereScale = 8000.0f;
	constexpr float SunIntensity = 20.0f;
	constexpr float StartDayFraction = 0.0f;
	float SunTiltDeg() { return AstrosolGameConfig::GetFloat(TEXT("sun_tilt_deg"), 20.0f); }
	float SunStartElevationDeg() { return AstrosolGameConfig::GetFloat(TEXT("sun_start_elevation"), -6.0f); }
	constexpr float BaseExposureBias = 9.2f;
	constexpr float SunLookExposureBump = 0.55f;
	constexpr float BaseBloom = 0.0f;
	constexpr float SunLookBloom = 0.0f;
	constexpr float BloomThreshold = 0.85f;
	constexpr float BaseLensFlare = 0.0f;
	constexpr float SunLookLensFlare = 0.35f;
	constexpr float SunLookRampSeconds = 0.28f;
	constexpr int32 SunGlowTextureSize = 256;
	constexpr float SunGlareHideStrength = 0.01f;
	constexpr int32 SunRimSampleCount = 30;
	constexpr float SunRimDepthMarginCm = 800.0f;

	constexpr float GiantPhaseDeg = -10.0f;
	float GiantOrbitRatio() { return AstrosolGameConfig::GetFloat(TEXT("giant_orbit_ratio"), 1.1f); }
	float GiantTiltDeg() { return AstrosolGameConfig::GetFloat(TEXT("giant_tilt_deg"), 15.0f); }
	constexpr float GiantLegacyRadiusCm = 12000.0f;
	constexpr float GiantLegacyDistanceCm = 40000.0f;
	constexpr float GiantPlanetPixels = 555.0f;
	constexpr float GiantImageWidth = 1280.0f;
	constexpr float GiantImageHeight = 720.0f;
	constexpr float GiantInFrontOfSunCm = 1600.0f;
	constexpr float DefaultSunLightEnergy = 2.475f;
	float SunLightEnergy() { return AstrosolGameConfig::GetFloat(TEXT("sun_light_energy"), DefaultSunLightEnergy); }
	float GiantLightEnergy() { return AstrosolGameConfig::GetFloat(TEXT("giant_light_energy"), 0.30f); }
	float GiantLampStartDeg() { return AstrosolGameConfig::GetFloat(TEXT("giant_horizon_light_start_deg"), -8.0f); }
	float GiantLampFullDeg() { return AstrosolGameConfig::GetFloat(TEXT("giant_horizon_light_full_deg"), 8.0f); }
	constexpr int32 GiantForwardShadingPriority = 0;
	constexpr int32 SunForwardShadingPriority = 1;
	const FLinearColor GiantLightColor(0.16f, 0.34f, 0.24f);
}

AAstrosolSkyRig::AAstrosolSkyRig()
{
	PrimaryActorTick.bCanEverTick = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	StarSphere = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StarSphere"));
	StarSphere->SetupAttachment(Root);
	StarSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StarSphere->SetCastShadow(false);
	StarSphere->SetTranslucentSortPriority(-100);
	StarSphere->SetRelativeScale3D(FVector(-AstrosolSky::StarSphereScale, AstrosolSky::StarSphereScale, AstrosolSky::StarSphereScale));

	SunGlow = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SunGlow"));
	SunGlow->SetupAttachment(Root);
	SunGlow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SunGlow->SetCastShadow(false);
	SunGlow->SetAbsolute(true, true, true);
	SunGlow->SetTranslucentSortPriority(-1);

	SunCorona = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SunCorona"));
	SunCorona->SetupAttachment(Root);
	SunCorona->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SunCorona->SetCastShadow(false);
	SunCorona->SetAbsolute(true, true, true);
	SunCorona->SetTranslucentSortPriority(0);

	SunSurface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SunSurface"));
	SunSurface->SetupAttachment(Root);
	SunSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SunSurface->SetCastShadow(false);
	SunSurface->SetAbsolute(true, true, true);
	SunSurface->SetTranslucentSortPriority(1);

	GiantRingsCard = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GiantRingsCard"));
	GiantRingsCard->SetupAttachment(Root);
	GiantRingsCard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GiantRingsCard->SetCastShadow(false);
	GiantRingsCard->SetAbsolute(true, true, true);
	GiantRingsCard->SetTranslucentSortPriority(2);

	GiantCard = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GiantCard"));
	GiantCard->SetupAttachment(Root);
	GiantCard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GiantCard->SetCastShadow(false);
	GiantCard->SetAbsolute(true, true, true);
	GiantCard->SetTranslucentSortPriority(3);

	GiantLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("GiantLight"));
	GiantLight->SetupAttachment(Root);
	GiantLight->SetMobility(EComponentMobility::Movable);
	GiantLight->SetLightColor(AstrosolSky::GiantLightColor);
	GiantLight->SetIntensity(0.0f);
	GiantLight->SetCastShadows(false);
	GiantLight->SetVisibility(false);
	GiantLight->SetAtmosphereSunLight(false);
	GiantLight->ForwardShadingPriority = AstrosolSky::GiantForwardShadingPriority;

	Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Exposure"));
	Exposure->SetupAttachment(Root);
	Exposure->bUnbound = true;
	Exposure->Settings.bOverride_AutoExposureMethod = true;
	Exposure->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	Exposure->Settings.bOverride_AutoExposureBias = true;
	Exposure->Settings.AutoExposureBias = AstrosolSky::BaseExposureBias;
	Exposure->Settings.bOverride_BloomIntensity = true;
	Exposure->Settings.BloomIntensity = AstrosolSky::BaseBloom;
	Exposure->Settings.bOverride_BloomThreshold = true;
	Exposure->Settings.BloomThreshold = AstrosolSky::BloomThreshold;
	Exposure->Settings.bOverride_LensFlareIntensity = true;
	Exposure->Settings.LensFlareIntensity = AstrosolSky::BaseLensFlare;
	Exposure->Settings.bOverride_LensFlareThreshold = true;
	Exposure->Settings.LensFlareThreshold = 1.2f;
	Exposure->Settings.bOverride_LensFlareBokehSize = true;
	Exposure->Settings.LensFlareBokehSize = 2.4f;
	Exposure->Settings.bOverride_MotionBlurAmount = true;
	Exposure->Settings.MotionBlurAmount = 0.0f;

	SunDirection = CurrentSunDirection();
	GiantDirection = CurrentGiantDirection();
}

void AAstrosolSkyRig::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	EnsureSkyMeshes();
	ApplySkyMaterials();
	DayLengthSeconds = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("day_length_minutes"), 10.0f), 0.1f) * 60.0f;
	UpdateSky(0.0f);
	DriveSunLight();
	DriveGiantLight();
}

void AAstrosolSkyRig::BeginPlay()
{
	Super::BeginPlay();
	EnsureSkyMeshes();
	ApplySkyMaterials();
	HideAtmosphere();
	DayLengthSeconds = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("day_length_minutes"), 10.0f), 0.1f) * 60.0f;
	ElapsedSeconds = FMath::Max(DayLengthSeconds, 1.0f) * AstrosolSky::StartDayFraction;
	GiantElapsedSeconds = 0.0f;
	UpdateSky(0.0f);
	DriveSunLight();
	DriveGiantLight();
}

void AAstrosolSkyRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateSky(DeltaSeconds);
	UpdateSunLook(DeltaSeconds);
	DriveSunLight();
	DriveGiantLight();
}

void AAstrosolSkyRig::EnsureSkyMeshes()
{
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (!SphereMesh)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig star mesh"),
			TEXT("AAstrosolSkyRig::EnsureSkyMeshes"),
			TEXT("Engine sphere mesh failed to load"));
	}
	else if (StarSphere)
	{
		StarSphere->SetStaticMesh(SphereMesh);
	}

	if (!PlaneMesh)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun mesh"),
			TEXT("AAstrosolSkyRig::EnsureSkyMeshes"),
			TEXT("Engine plane mesh failed to load"));
		if (!bLoggedMissingGiantMesh)
		{
			bLoggedMissingGiantMesh = true;
			AstrosolLogFailure(
				TEXT("AstrosolSkyRig giant mesh"),
				TEXT("AAstrosolSkyRig::EnsureSkyMeshes"),
				TEXT("Engine plane mesh failed to load for the gas giant card"));
		}
		return;
	}

	if (SunSurface)
	{
		SunSurface->SetStaticMesh(PlaneMesh);
	}
	if (SunCorona)
	{
		SunCorona->SetStaticMesh(PlaneMesh);
	}
	if (SunGlow)
	{
		SunGlow->SetStaticMesh(PlaneMesh);
	}
	else if (!bLoggedMissingGlowMesh)
	{
		bLoggedMissingGlowMesh = true;
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun glow mesh"),
			TEXT("AAstrosolSkyRig::EnsureSkyMeshes"),
			TEXT("Sun glow card component is missing"));
	}
	if (GiantCard)
	{
		GiantCard->SetStaticMesh(PlaneMesh);
	}
	else if (!bLoggedMissingGiantMesh)
	{
		bLoggedMissingGiantMesh = true;
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig giant mesh"),
			TEXT("AAstrosolSkyRig::EnsureSkyMeshes"),
			TEXT("Giant card component is missing"));
	}
	if (GiantRingsCard)
	{
		GiantRingsCard->SetStaticMesh(PlaneMesh);
	}
}

void AAstrosolSkyRig::ApplySkyMaterials()
{
	if (UMaterialInterface* StarMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Astrosol/Sky/Materials/MI_Starfield.MI_Starfield")))
	{
		if (StarSphere)
		{
			StarSphere->SetMaterial(0, StarMaterial);
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig star material"),
			TEXT("AAstrosolSkyRig::ApplySkyMaterials"),
			TEXT("MI_Starfield failed to load"));
	}

	if (UMaterialInterface* SunMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Astrosol/Sky/Materials/MI_SunSurface.MI_SunSurface")))
	{
		if (SunSurface)
		{
			SunSurface->SetMaterial(0, SunMaterial);
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun material"),
			TEXT("AAstrosolSkyRig::ApplySkyMaterials"),
			TEXT("MI_SunSurface failed to load"));
	}

	if (UMaterialInterface* CoronaMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Astrosol/Sky/Materials/MI_SunCorona.MI_SunCorona")))
	{
		if (SunCorona)
		{
			SunCorona->SetMaterial(0, CoronaMaterial);
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig corona material"),
			TEXT("AAstrosolSkyRig::ApplySkyMaterials"),
			TEXT("MI_SunCorona failed to load"));
	}

	EnsureSunGlowTexture();
	if (UMaterialInterface* UnlitSky = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Astrosol/Materials/Masters/M_UnlitSky.M_UnlitSky")))
	{
		if (SunGlow)
		{
			SunGlowMaterialInstance = SunGlow->CreateDynamicMaterialInstance(0, UnlitSky);
			if (SunGlowMaterialInstance)
			{
				if (SunGlowTexture)
				{
					SunGlowMaterialInstance->SetTextureParameterValue(TEXT("SkyTexture"), SunGlowTexture);
				}
				SunGlowMaterialInstance->SetScalarParameterValue(TEXT("SkyBrightness"), AstrosolSky::SunGlowBrightness);
			}
			else if (!bLoggedMissingGlowMaterial)
			{
				bLoggedMissingGlowMaterial = true;
				AstrosolLogFailure(
					TEXT("AstrosolSkyRig sun glow material"),
					TEXT("AAstrosolSkyRig::ApplySkyMaterials"),
					TEXT("Sun glow dynamic material failed to create"));
			}
		}
	}
	else if (!bLoggedMissingGlowMaterial)
	{
		bLoggedMissingGlowMaterial = true;
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun glow material"),
			TEXT("AAstrosolSkyRig::ApplySkyMaterials"),
			TEXT("M_UnlitSky failed to load for the sun glow"));
	}

	if (UMaterialInterface* GiantMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Astrosol/Sky/Materials/MI_GasGiant.MI_GasGiant")))
	{
		if (GiantCard)
		{
			GiantMaterialInstance = GiantCard->CreateDynamicMaterialInstance(0, GiantMaterial);
			if (GiantMaterialInstance)
			{
				GiantMaterialInstance->SetScalarParameterValue(TEXT("SkyBrightness"), 1.0f);
			}
			else
			{
				GiantCard->SetMaterial(0, GiantMaterial);
				if (!bLoggedMissingGiantBrightness)
				{
					bLoggedMissingGiantBrightness = true;
					AstrosolLogFailure(
						TEXT("AstrosolSkyRig giant brightness"),
						TEXT("AAstrosolSkyRig::ApplySkyMaterials"),
						TEXT("Giant dynamic material failed to create, so the card keeps the instance picture color"));
				}
			}
		}
	}
	else if (!bLoggedMissingGiantMaterial)
	{
		bLoggedMissingGiantMaterial = true;
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig giant material"),
			TEXT("AAstrosolSkyRig::ApplySkyMaterials"),
			TEXT("MI_GasGiant failed to load"));
	}

	if (GiantRingsCard)
	{
		GiantRingsCard->SetVisibility(false);
		GiantRingsCard->SetHiddenInGame(true);
	}
}

FString AAstrosolSkyRig::GetClockText() const
{
	const float AngleDeg = FMath::RadiansToDegrees(CurrentSunAngle());
	float Hours = 6.0f + AngleDeg / 15.0f;
	Hours = FMath::Fmod(Hours + 24.0f, 24.0f);
	const int32 Hour = FMath::FloorToInt(Hours);
	const int32 Minute = FMath::Clamp(FMath::FloorToInt((Hours - static_cast<float>(Hour)) * 60.0f), 0, 59);
	return FString::Printf(TEXT("%02d:%02d"), Hour, Minute);
}

float AAstrosolSkyRig::CurrentSunAngle() const
{
	const float DayLength = FMath::Max(DayLengthSeconds, 1.0f);
	return FMath::DegreesToRadians(AstrosolSky::SunStartElevationDeg()) + UE_TWO_PI * (ElapsedSeconds / DayLength);
}

FVector AAstrosolSkyRig::CurrentSunDirection() const
{
	const float SunAngle = CurrentSunAngle();
	const float SunTilt = FMath::DegreesToRadians(AstrosolSky::SunTiltDeg());
	const float SunSin = FMath::Sin(SunAngle);
	return GodotDirToUnreal(
		FMath::Cos(SunAngle),
		SunSin * FMath::Cos(SunTilt),
		SunSin * FMath::Sin(SunTilt)).GetSafeNormal();
}

float AAstrosolSkyRig::GiantPeriodSeconds() const
{
	return FMath::Max(DayLengthSeconds, 1.0f) * AstrosolSky::GiantOrbitRatio();
}

float AAstrosolSkyRig::GiantPlanetRadiusCm() const
{
	return AstrosolSky::GiantLegacyRadiusCm * (AstrosolSky::SunDrawDistanceCm / AstrosolSky::GiantLegacyDistanceCm);
}

FVector AAstrosolSkyRig::CurrentGiantDirection() const
{
	const float Tilt = FMath::DegreesToRadians(AstrosolSky::GiantTiltDeg());
	const FVector Axis = FVector(0.0f, -FMath::Sin(Tilt), FMath::Cos(Tilt)).GetSafeNormal();
	const FVector GodotUp(0.0f, 1.0f, 0.0f);
	const FVector GodotRight(1.0f, 0.0f, 0.0f);
	FVector OrbitU = FVector::CrossProduct(Axis, GodotUp);
	if (OrbitU.SizeSquared() < 0.000001f)
	{
		OrbitU = FVector::CrossProduct(Axis, GodotRight);
	}
	OrbitU = OrbitU.GetSafeNormal();
	const FVector OrbitV = FVector::CrossProduct(Axis, OrbitU).GetSafeNormal();
	const float Period = FMath::Max(GiantPeriodSeconds(), 0.001f);
	const float Angle = FMath::DegreesToRadians(AstrosolSky::GiantPhaseDeg) + UE_TWO_PI * (GiantElapsedSeconds / Period);
	const FVector GodotDir = OrbitU * FMath::Cos(Angle) + OrbitV * FMath::Sin(Angle);
	return GodotDirToUnreal(GodotDir.X, GodotDir.Y, GodotDir.Z).GetSafeNormal();
}

float AAstrosolSkyRig::CurrentSunCoverFactor() const
{
	if (SunDirection.SizeSquared() < 0.000001f || GiantDirection.SizeSquared() < 0.000001f)
	{
		return 1.0f;
	}

	const float Separation = FMath::Acos(FMath::Clamp(FVector::DotProduct(SunDirection.GetSafeNormal(), GiantDirection.GetSafeNormal()), -1.0f, 1.0f));
	const float DrawnSunRadiusCm = AstrosolSky::SunDiscRadiusCm * (AstrosolSky::SunDrawDistanceCm / 250000.0f);
	const float GiantAngular = FMath::Atan(GiantPlanetRadiusCm() / AstrosolSky::SunDrawDistanceCm);
	const float SunAngular = FMath::Atan(DrawnSunRadiusCm / AstrosolSky::SunDrawDistanceCm);
	const float Inner = GiantAngular - SunAngular;
	const float Outer = GiantAngular + SunAngular;
	if (Separation <= Inner)
	{
		return 0.0f;
	}
	if (Separation >= Outer)
	{
		return 1.0f;
	}
	const float Width = Outer - Inner;
	if (Width <= 0.000001f)
	{
		return 1.0f;
	}
	return (Separation - Inner) / Width;
}

void AAstrosolSkyRig::UpdateSky(float DeltaSeconds)
{
	const float DayLength = FMath::Max(DayLengthSeconds, 1.0f);
	const float GiantPeriod = FMath::Max(GiantPeriodSeconds(), 1.0f);
	if (DeltaSeconds > 0.0f)
	{
		ElapsedSeconds = FMath::Fmod(ElapsedSeconds + DeltaSeconds, DayLength);
		GiantElapsedSeconds = FMath::Fmod(GiantElapsedSeconds + DeltaSeconds, GiantPeriod);
	}

	SunDirection = CurrentSunDirection();
	GiantDirection = CurrentGiantDirection();
	SunCoverFactor = CurrentSunCoverFactor();
	const float SunElev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SunDirection.Z, -1.0f, 1.0f)));
	const float GiantElev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(GiantDirection.Z, -1.0f, 1.0f)));
	SunLampFraction = LampFraction(SunElev, -4.0f, 4.0f) * SunCoverFactor;
	GiantLampFraction = LampFraction(GiantElev, AstrosolSky::GiantLampStartDeg(), AstrosolSky::GiantLampFullDeg());

	const FVector Camera = CameraLocation();
	if (StarSphere)
	{
		StarSphere->SetWorldLocation(Camera);
		const float SunTilt = FMath::DegreesToRadians(AstrosolSky::SunTiltDeg());
		const FVector StarAxis = GodotDirToUnreal(0.0f, -FMath::Sin(SunTilt), FMath::Cos(SunTilt)).GetSafeNormal();
		StarSphere->SetWorldRotation(FQuat(StarAxis, -CurrentSunAngle()));
	}

	const float SunSize = AstrosolSky::SunDiscRadiusCm * 2.0f * (AstrosolSky::SunDrawDistanceCm / 250000.0f);
	PlaceCard(SunGlow, Camera, SunDirection, AstrosolSky::SunDrawDistanceCm + AstrosolSky::SunGlowBehindCm, SunSize * AstrosolSky::SunGlowScale, SunSize * AstrosolSky::SunGlowScale);
	PlaceCard(SunCorona, Camera, SunDirection, AstrosolSky::SunDrawDistanceCm + AstrosolSky::SunCoronaBehindCm, SunSize * AstrosolSky::SunCoronaScale, SunSize * AstrosolSky::SunCoronaScale);
	PlaceCard(SunSurface, Camera, SunDirection, AstrosolSky::SunDrawDistanceCm, SunSize, SunSize);

	const float GiantDistance = AstrosolSky::SunDrawDistanceCm - AstrosolSky::GiantInFrontOfSunCm;
	const float PlanetDiameter = GiantPlanetRadiusCm() * 2.0f;
	const float GiantCardWidth = PlanetDiameter * (AstrosolSky::GiantImageWidth / AstrosolSky::GiantPlanetPixels);
	const float GiantCardHeight = GiantCardWidth * (AstrosolSky::GiantImageHeight / AstrosolSky::GiantImageWidth);
	PlaceCard(GiantCard, Camera, GiantDirection, GiantDistance, GiantCardWidth, GiantCardHeight);

	if (SunSurface)
	{
		SunSurface->SetVisibility(SunCoverFactor > 0.0f);
	}
	if (SunCorona)
	{
		SunCorona->SetVisibility(SunCoverFactor > 0.0f);
	}
	if (SunGlow)
	{
		SunGlow->SetVisibility(SunCoverFactor > 0.0f);
	}

}

void AAstrosolSkyRig::UpdateSunLook(float DeltaSeconds)
{
	if (!Exposure)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig exposure"),
			TEXT("AAstrosolSkyRig::UpdateSunLook"),
			TEXT("Sky exposure component is missing"));
		return;
	}

	const float Look = FVector::DotProduct(CameraForward(), SunDirection);
	const float SunElev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SunDirection.Z, -1.0f, 1.0f)));
	SunVisibleFraction = SunDiscVisibleFraction();
	const float Target = FMath::SmoothStep(0.86f, 0.992f, Look) * LampFraction(SunElev, -2.0f, 4.0f) * SunCoverFactor * SunVisibleFraction;
	const float Ramp = FMath::Max(AstrosolSky::SunLookRampSeconds, 0.01f);
	SunLookAmount = FMath::FInterpConstantTo(SunLookAmount, Target, DeltaSeconds, 1.0f / Ramp);

	Exposure->Settings.AutoExposureBias = AstrosolSky::BaseExposureBias + AstrosolSky::SunLookExposureBump * SunLookAmount;
	Exposure->Settings.BloomIntensity = AstrosolSky::BaseBloom + AstrosolSky::SunLookBloom * SunLookAmount;
	Exposure->Settings.LensFlareIntensity = AstrosolSky::BaseLensFlare + AstrosolSky::SunLookLensFlare * SunLookAmount;
	Exposure->Settings.LensFlareThreshold = FMath::Lerp(1.2f, 0.35f, SunLookAmount);
	DriveSunGlare();
}

void AAstrosolSkyRig::DriveSunLight()
{
	UDirectionalLightComponent* SunLight = nullptr;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			SunLight = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			if (SunLight)
			{
				break;
			}
		}
	}

	if (!SunLight)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun light"),
			TEXT("AAstrosolSkyRig::DriveSunLight"),
			TEXT("MoonWorld has no directional light to aim at the sun disc"));
		if (!bLoggedSunLampPriority)
		{
			bLoggedSunLampPriority = true;
			AstrosolLogFailure(
				TEXT("AstrosolSkyRig sun lamp priority"),
				TEXT("AAstrosolSkyRig::DriveSunLight"),
				TEXT("Sun directional light is missing, so ForwardShadingPriority cannot be set above the giant"));
		}
		SunLampFraction = 0.0f;
		return;
	}

	SunLight->SetForwardShadingPriority(AstrosolSky::SunForwardShadingPriority);
	if (SunLight->ForwardShadingPriority != AstrosolSky::SunForwardShadingPriority)
	{
		SunLight->ForwardShadingPriority = AstrosolSky::SunForwardShadingPriority;
		SunLight->MarkRenderStateDirty();
	}
	if (SunLight->ForwardShadingPriority != AstrosolSky::SunForwardShadingPriority && !bLoggedSunLampPriority)
	{
		bLoggedSunLampPriority = true;
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun lamp priority"),
			TEXT("AAstrosolSkyRig::DriveSunLight"),
			FString::Printf(
				TEXT("Sun ForwardShadingPriority stayed %d after asking for %d"),
				SunLight->ForwardShadingPriority,
				AstrosolSky::SunForwardShadingPriority));
	}

	const float SunElev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SunDirection.Z, -1.0f, 1.0f)));
	SunLampFraction = LampFraction(SunElev, -4.0f, 4.0f) * SunCoverFactor;
	SunLight->SetWorldRotation((-SunDirection).Rotation());
	const float SunScale = AstrosolSky::SunLightEnergy() / AstrosolSky::DefaultSunLightEnergy;
	SunLight->SetIntensity(AstrosolSky::SunIntensity * SunScale * SunLampFraction);
	SunLight->SetVisibility(SunLampFraction > 0.0f);
}

void AAstrosolSkyRig::DriveGiantLight()
{
	if (!GiantLight)
	{
		if (!bLoggedMissingGiantLamp)
		{
			bLoggedMissingGiantLamp = true;
			AstrosolLogFailure(
				TEXT("AstrosolSkyRig giant lamp"),
				TEXT("AAstrosolSkyRig::DriveGiantLight"),
				TEXT("Giant directional light component is missing"));
		}
		if (!bLoggedGiantLampPriority)
		{
			bLoggedGiantLampPriority = true;
			AstrosolLogFailure(
				TEXT("AstrosolSkyRig giant lamp priority"),
				TEXT("AAstrosolSkyRig::DriveGiantLight"),
				TEXT("Giant directional light is missing, so ForwardShadingPriority cannot be left at 0"));
		}
		GiantLampFraction = 0.0f;
		return;
	}

	GiantLight->SetForwardShadingPriority(AstrosolSky::GiantForwardShadingPriority);
	if (GiantLight->ForwardShadingPriority != AstrosolSky::GiantForwardShadingPriority)
	{
		GiantLight->ForwardShadingPriority = AstrosolSky::GiantForwardShadingPriority;
		GiantLight->MarkRenderStateDirty();
	}
	if (GiantLight->ForwardShadingPriority != AstrosolSky::GiantForwardShadingPriority && !bLoggedGiantLampPriority)
	{
		bLoggedGiantLampPriority = true;
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig giant lamp priority"),
			TEXT("AAstrosolSkyRig::DriveGiantLight"),
			FString::Printf(
				TEXT("Giant ForwardShadingPriority stayed %d after asking for %d"),
				GiantLight->ForwardShadingPriority,
				AstrosolSky::GiantForwardShadingPriority));
	}

	const float GiantElev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(GiantDirection.Z, -1.0f, 1.0f)));
	GiantLampFraction = LampFraction(GiantElev, AstrosolSky::GiantLampStartDeg(), AstrosolSky::GiantLampFullDeg());
	const float GiantIntensity = AstrosolSky::SunIntensity * (AstrosolSky::GiantLightEnergy() / AstrosolSky::DefaultSunLightEnergy);
	GiantLight->SetWorldRotation((-GiantDirection).Rotation());
	GiantLight->SetLightColor(AstrosolSky::GiantLightColor);
	GiantLight->SetIntensity(GiantIntensity * GiantLampFraction);
	GiantLight->SetVisibility(GiantLampFraction > 0.0f);
	GiantLight->SetCastShadows(GiantLampFraction > 0.0f);
}

void AAstrosolSkyRig::HideAtmosphere()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig atmosphere"),
			TEXT("AAstrosolSkyRig::HideAtmosphere"),
			TEXT("Sky rig has no world"));
		return;
	}

	int32 HiddenCount = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->FindComponentByClass<USkyAtmosphereComponent>())
		{
			It->SetActorHiddenInGame(true);
			It->SetActorEnableCollision(false);
			++HiddenCount;
		}
	}

	if (HiddenCount == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig atmosphere"),
			TEXT("AAstrosolSkyRig::HideAtmosphere"),
			TEXT("No SkyAtmosphere actor was found to hide"));
	}
}

FVector AAstrosolSkyRig::CameraLocation() const
{
	if (APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		return CameraManager->GetCameraLocation();
	}
	return GetActorLocation();
}

FVector AAstrosolSkyRig::CameraForward() const
{
	if (APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		return CameraManager->GetCameraRotation().Vector();
	}
	return GetActorForwardVector();
}

void AAstrosolSkyRig::PlaceCard(UStaticMeshComponent* Card, const FVector& Camera, const FVector& Direction, float Distance, float WidthCm, float HeightCm) const
{
	if (!Card)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sky card"),
			TEXT("AAstrosolSkyRig::PlaceCard"),
			TEXT("Sky card component is missing"));
		return;
	}

	const FVector SafeDir = Direction.GetSafeNormal();
	Card->SetWorldLocation(Camera + SafeDir * Distance);
	Card->SetWorldRotation(FRotationMatrix::MakeFromZ(-SafeDir).Rotator());
	Card->SetWorldScale3D(FVector(WidthCm / 100.0f, HeightCm / 100.0f, 1.0f));
}

FVector AAstrosolSkyRig::GodotDirToUnreal(float GodotX, float GodotY, float GodotZ)
{
	return FVector(GodotX, GodotZ, GodotY);
}

float AAstrosolSkyRig::LampFraction(float ElevationDeg, float StartDeg, float FullDeg)
{
	if (ElevationDeg <= StartDeg)
	{
		return 0.0f;
	}
	if (ElevationDeg >= FullDeg)
	{
		return 1.0f;
	}
	return (ElevationDeg - StartDeg) / (FullDeg - StartDeg);
}

void AAstrosolSkyRig::EnsureSunGlowTexture()
{
	if (SunGlowTexture)
	{
		return;
	}

	SunGlowTexture = UTexture2D::CreateTransient(AstrosolSky::SunGlowTextureSize, AstrosolSky::SunGlowTextureSize, PF_B8G8R8A8);
	if (!SunGlowTexture || !SunGlowTexture->GetPlatformData() || SunGlowTexture->GetPlatformData()->Mips.Num() <= 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun glow texture"),
			TEXT("AAstrosolSkyRig::EnsureSunGlowTexture"),
			TEXT("Failed to create the sun glow texture"));
		SunGlowTexture = nullptr;
		return;
	}

	SunGlowTexture->CompressionSettings = TC_EditorIcon;
	SunGlowTexture->SRGB = true;
	SunGlowTexture->LODGroup = TEXTUREGROUP_Effects;
	FTexture2DMipMap& Mip = SunGlowTexture->GetPlatformData()->Mips[0];
	FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	if (!Pixels)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun glow texture"),
			TEXT("AAstrosolSkyRig::EnsureSunGlowTexture"),
			TEXT("Could not lock the sun glow texture pixels"));
		SunGlowTexture = nullptr;
		return;
	}

	const int32 Size = AstrosolSky::SunGlowTextureSize;
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const float U = (static_cast<float>(X) / static_cast<float>(Size - 1)) * 2.0f - 1.0f;
			const float V = (static_cast<float>(Y) / static_cast<float>(Size - 1)) * 2.0f - 1.0f;
			const float Radius = FMath::Sqrt(U * U + V * V);
			const float Core = FMath::Exp(-Radius * Radius * 10.0f);
			const float Halo = FMath::Exp(-Radius * 3.4f);
			const float Alpha = FMath::Clamp((Core * 0.95f + Halo * 0.55f) * (1.0f - FMath::SmoothStep(0.82f, 1.0f, Radius)), 0.0f, 1.0f);
			Pixels[Y * Size + X] = FColor(255, 247, 230, static_cast<uint8>(Alpha * 255.0f));
		}
	}
	Mip.BulkData.Unlock();
	SunGlowTexture->UpdateResource();
}

float AAstrosolSkyRig::SunDiscVisibleFraction() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun rim"),
			TEXT("AAstrosolSkyRig::SunDiscVisibleFraction"),
			TEXT("Sky rig has no world, so the sun disc rim cannot be traced"));
		return 0.0f;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController)
	{
		return 0.0f;
	}

	const FVector Camera = CameraLocation();
	const FVector SunDir = SunDirection.GetSafeNormal();
	if (SunDir.SizeSquared() < 0.000001f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun rim"),
			TEXT("AAstrosolSkyRig::SunDiscVisibleFraction"),
			TEXT("Sun direction collapsed, so the sun disc rim cannot be traced"));
		return 0.0f;
	}

	const FVector SunCenter = Camera + SunDir * AstrosolSky::SunDrawDistanceCm;
	const float DrawnRadiusCm = AstrosolSky::SunDiscRadiusCm * (AstrosolSky::SunDrawDistanceCm / 250000.0f);
	FVector DiscUp = FVector::UpVector - SunDir * FVector::DotProduct(FVector::UpVector, SunDir);
	if (DiscUp.SizeSquared() < 0.000001f)
	{
		DiscUp = FVector::CrossProduct(SunDir, FVector::RightVector);
	}
	DiscUp = DiscUp.GetSafeNormal();
	const FVector DiscRight = FVector::CrossProduct(DiscUp, SunDir).GetSafeNormal();
	if (DiscRight.SizeSquared() < 0.000001f || DiscUp.SizeSquared() < 0.000001f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSkyRig sun rim"),
			TEXT("AAstrosolSkyRig::SunDiscVisibleFraction"),
			TEXT("Sun disc axes collapsed, so the 30 rim points cannot be placed"));
		return 0.0f;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolSunGlareTrace), true);
	Params.AddIgnoredActor(this);
	if (APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		if (AActor* ViewTarget = CameraManager->GetViewTarget())
		{
			Params.AddIgnoredActor(ViewTarget);
		}
	}

	int32 SizeX = 0;
	int32 SizeY = 0;
	PlayerController->GetViewportSize(SizeX, SizeY);

	int32 VisibleCount = 0;
	for (int32 Index = 0; Index < AstrosolSky::SunRimSampleCount; ++Index)
	{
		const float Angle = (UE_TWO_PI * static_cast<float>(Index)) / static_cast<float>(AstrosolSky::SunRimSampleCount);
		const FVector RimPoint = SunCenter + (DiscRight * FMath::Cos(Angle) + DiscUp * FMath::Sin(Angle)) * DrawnRadiusCm;
		if (SizeX > 0 && SizeY > 0)
		{
			FVector2D Screen;
			if (!PlayerController->ProjectWorldLocationToScreen(RimPoint, Screen, true))
			{
				continue;
			}
			const float U = Screen.X / static_cast<float>(SizeX);
			const float V = Screen.Y / static_cast<float>(SizeY);
			if (U < 0.0f || U > 1.0f || V < 0.0f || V > 1.0f)
			{
				continue;
			}
		}

		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, Camera, RimPoint, ECC_Visibility, Params);
		if (!bHit)
		{
			++VisibleCount;
			continue;
		}

		const float RimDistance = FVector::Distance(Camera, RimPoint);
		if (Hit.Distance + AstrosolSky::SunRimDepthMarginCm >= RimDistance)
		{
			++VisibleCount;
		}
	}

	return static_cast<float>(VisibleCount) / static_cast<float>(AstrosolSky::SunRimSampleCount);
}

void AAstrosolSkyRig::DriveSunGlare()
{
	UAstrosolHudWidget* Hud = nullptr;
	TArray<UUserWidget*> HudWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, HudWidgets, UAstrosolHudWidget::StaticClass(), false);
	for (UUserWidget* Widget : HudWidgets)
	{
		Hud = Cast<UAstrosolHudWidget>(Widget);
		if (Hud)
		{
			break;
		}
	}

	if (!Hud)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController)
	{
		Hud->HideSunGlare();
		if (!bLoggedSunTrace)
		{
			bLoggedSunTrace = true;
			AstrosolLogFailure(
				TEXT("AstrosolSkyRig sun glare"),
				TEXT("AAstrosolSkyRig::DriveSunGlare"),
				TEXT("No player controller to place the look-at-sun glare"));
		}
		return;
	}

	const float Look = FVector::DotProduct(CameraForward(), SunDirection);
	const float SunElev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SunDirection.Z, -1.0f, 1.0f)));
	const float Lamp = LampFraction(SunElev, -2.0f, 4.0f) * SunCoverFactor;
	if (Look <= 0.0f || Lamp <= 0.001f || SunCoverFactor <= 0.0f || SunVisibleFraction <= 0.0f)
	{
		Hud->HideSunGlare();
		return;
	}

	int32 SizeX = 0;
	int32 SizeY = 0;
	PlayerController->GetViewportSize(SizeX, SizeY);
	if (SizeX < 1 || SizeY < 1)
	{
		Hud->HideSunGlare();
		if (!bLoggedSunTrace)
		{
			bLoggedSunTrace = true;
			AstrosolLogFailure(
				TEXT("AstrosolSkyRig sun glare"),
				TEXT("AAstrosolSkyRig::DriveSunGlare"),
				TEXT("Viewport size is empty, so the look-at-sun glare cannot be placed"));
		}
		return;
	}

	const FVector SunPoint = CameraLocation() + SunDirection.GetSafeNormal() * AstrosolSky::SunDrawDistanceCm;
	FVector2D Screen;
	if (!PlayerController->ProjectWorldLocationToScreen(SunPoint, Screen, true))
	{
		Hud->HideSunGlare();
		return;
	}

	const float Facing = FMath::Clamp(Look, 0.0f, 1.0f);
	float LookWeight = FMath::Pow(Facing, 1.55f);
	LookWeight = FMath::Lerp(LookWeight, 1.0f, FMath::Pow(Facing, 10.0f));
	const float Strength = Lamp * LookWeight * SunVisibleFraction;
	if (Strength <= AstrosolSky::SunGlareHideStrength)
	{
		Hud->HideSunGlare();
		return;
	}

	const FVector2D SunUV(Screen.X / static_cast<float>(SizeX), Screen.Y / static_cast<float>(SizeY));
	const float Aspect = static_cast<float>(SizeX) / static_cast<float>(SizeY);
	Hud->ApplySunGlare(SunUV, Strength, Aspect);
}
