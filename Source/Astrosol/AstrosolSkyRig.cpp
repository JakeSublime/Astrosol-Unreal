#include "AstrosolSkyRig.h"

#include "Astrosol.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

namespace AstrosolSky
{
	constexpr float SunDrawDistanceCm = 268000.0f;
	constexpr float SunDiscRadiusCm = 250000.0f * (16.0f / 480.0f) * 1.05f;
	constexpr float SunCoronaScale = 2.65f;
	constexpr float SunCoronaBehindCm = 2400.0f;
	constexpr float StarSphereScale = 8000.0f;
	constexpr float SunIntensity = 20.0f;
	constexpr float SunTiltDeg = 20.0f;
	constexpr float SunStartElevationDeg = -6.0f;
	constexpr float StartDayFraction = 0.30f;
	constexpr float BaseExposureBias = 9.2f;
	constexpr float SunLookExposureBump = 0.55f;
	constexpr float BaseBloom = 0.42f;
	constexpr float SunLookBloom = 0.28f;
	constexpr float BloomThreshold = 0.85f;
	constexpr float BaseLensFlare = 0.0f;
	constexpr float SunLookLensFlare = 0.35f;
	constexpr float SunLookRampSeconds = 0.28f;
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
}

void AAstrosolSkyRig::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	EnsureSkyMeshes();
	ApplySkyMaterials();
	UpdateSky(0.0f);
}

void AAstrosolSkyRig::BeginPlay()
{
	Super::BeginPlay();
	EnsureSkyMeshes();
	ApplySkyMaterials();
	HideAtmosphere();
	ElapsedSeconds = FMath::Max(DayLengthSeconds, 1.0f) * AstrosolSky::StartDayFraction;
	UpdateSky(0.0f);
	DriveSunLight();
}

void AAstrosolSkyRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateSky(DeltaSeconds);
	UpdateSunLook(DeltaSeconds);
	DriveSunLight();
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
	return FMath::DegreesToRadians(AstrosolSky::SunStartElevationDeg) + UE_TWO_PI * (ElapsedSeconds / DayLength);
}

FVector AAstrosolSkyRig::CurrentSunDirection() const
{
	const float SunAngle = CurrentSunAngle();
	const float SunTilt = FMath::DegreesToRadians(AstrosolSky::SunTiltDeg);
	const float SunSin = FMath::Sin(SunAngle);
	return GodotDirToUnreal(
		FMath::Cos(SunAngle),
		SunSin * FMath::Cos(SunTilt),
		SunSin * FMath::Sin(SunTilt)).GetSafeNormal();
}

void AAstrosolSkyRig::UpdateSky(float DeltaSeconds)
{
	const float DayLength = FMath::Max(DayLengthSeconds, 1.0f);
	if (DeltaSeconds > 0.0f)
	{
		ElapsedSeconds = FMath::Fmod(ElapsedSeconds + DeltaSeconds, DayLength);
	}

	SunDirection = CurrentSunDirection();

	const FVector Camera = CameraLocation();
	if (StarSphere)
	{
		StarSphere->SetWorldLocation(Camera);
		const float SunTilt = FMath::DegreesToRadians(AstrosolSky::SunTiltDeg);
		const FVector StarAxis = GodotDirToUnreal(0.0f, -FMath::Sin(SunTilt), FMath::Cos(SunTilt)).GetSafeNormal();
		StarSphere->SetWorldRotation(FQuat(StarAxis, -CurrentSunAngle()));
	}

	const float SunSize = AstrosolSky::SunDiscRadiusCm * 2.0f * (AstrosolSky::SunDrawDistanceCm / 250000.0f);
	PlaceCard(SunCorona, Camera, SunDirection, AstrosolSky::SunDrawDistanceCm + AstrosolSky::SunCoronaBehindCm, SunSize * AstrosolSky::SunCoronaScale, SunSize * AstrosolSky::SunCoronaScale);
	PlaceCard(SunSurface, Camera, SunDirection, AstrosolSky::SunDrawDistanceCm, SunSize, SunSize);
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
	const float Target = FMath::SmoothStep(0.86f, 0.992f, Look) * LampFraction(SunElev, -2.0f, 4.0f);
	const float Ramp = FMath::Max(AstrosolSky::SunLookRampSeconds, 0.01f);
	SunLookAmount = FMath::FInterpConstantTo(SunLookAmount, Target, DeltaSeconds, 1.0f / Ramp);

	Exposure->Settings.AutoExposureBias = AstrosolSky::BaseExposureBias + AstrosolSky::SunLookExposureBump * SunLookAmount;
	Exposure->Settings.BloomIntensity = AstrosolSky::BaseBloom + AstrosolSky::SunLookBloom * SunLookAmount;
	Exposure->Settings.LensFlareIntensity = AstrosolSky::BaseLensFlare + AstrosolSky::SunLookLensFlare * SunLookAmount;
	Exposure->Settings.LensFlareThreshold = FMath::Lerp(1.2f, 0.35f, SunLookAmount);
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
		return;
	}

	const float SunElev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SunDirection.Z, -1.0f, 1.0f)));
	const float Fraction = LampFraction(SunElev, -4.0f, 4.0f);
	SunLight->SetWorldRotation((-SunDirection).Rotation());
	SunLight->SetIntensity(AstrosolSky::SunIntensity * Fraction);
	SunLight->SetVisibility(Fraction > 0.0f);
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
			TEXT("AstrosolSkyRig sun card"),
			TEXT("AAstrosolSkyRig::PlaceCard"),
			TEXT("Sun card component is missing"));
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
