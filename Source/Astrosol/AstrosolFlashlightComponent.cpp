#include "AstrosolFlashlightComponent.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolDevFlags.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSuitComponent.h"
#include "AstrosolSurvivalComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"

namespace AstrosolFlashlight
{
	// Old helmet-lamp offset, Godot meters (right, up, forward): (0.28, 0.22, 0.08).
	// Unreal camera space is centimeters: X forward, Y right, Z up.
	const FVector LampOffsetCm(8.0f, 28.0f, 22.0f);
	const FLinearColor LampColor(0.95f, 0.97f, 1.0f, 1.0f);
	// Play energy stays 1.84. Unreal unitless spots default to 5000, so the lamp
	// uses that scale. Passing 1.84 through as Unreal intensity left the ground dark.
	constexpr float LampEnergy = 1.84f;
	constexpr float LampUnrealDefaultIntensity = 5000.0f;
	constexpr float LampIntensity = LampEnergy * LampUnrealDefaultIntensity;
	constexpr float LampConeDeg = 42.0f;
	constexpr float LampHardReachCm = 4000.0f;
	constexpr float LampSpecular = 0.25f;
	const FName CameraSocket(TEXT("CameraSocket"));
	const FLinearColor InteriorColor(1.0f, 0.12f, 0.10f, 1.0f);
	constexpr float InteriorIntensity = 120.0f;
	constexpr float InteriorReachCm = 36.0f;
}

UAstrosolFlashlightComponent::UAstrosolFlashlightComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAstrosolFlashlightComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureLamp();
	EnsureInteriorLamp();
	AttachLampToCamera();
	AttachToHelmet();
	bLampOn = false;
	ApplyLampState();
}

void UAstrosolFlashlightComponent::EnsureLamp()
{
	if (Lamp)
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight owner"),
			TEXT("UAstrosolFlashlightComponent::EnsureLamp"),
			TEXT("Flashlight has no owner, so the spotlight cannot be created"));
		return;
	}

	// Scene components must live on the actor. A spotlight created as a default
	// subobject of this ActorComponent never entered the world, so F played the
	// cue and left the lamp dark.
	Lamp = NewObject<USpotLightComponent>(Owner, TEXT("FlashlightLamp"));
	if (!Lamp)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight lamp"),
			TEXT("UAstrosolFlashlightComponent::EnsureLamp"),
			TEXT("Failed to create the flashlight spotlight"));
		return;
	}

	ConfigureLamp();
	Lamp->RegisterComponent();
	if (!Lamp->IsRegistered())
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight lamp"),
			TEXT("UAstrosolFlashlightComponent::EnsureLamp"),
			TEXT("Flashlight spotlight did not register with the world"));
	}
}

void UAstrosolFlashlightComponent::ConfigureLamp()
{
	if (!Lamp)
	{
		return;
	}

	Lamp->SetMobility(EComponentMobility::Movable);
	Lamp->SetVisibility(false);
	Lamp->SetHiddenInGame(true);
	Lamp->SetCastShadows(false);
	Lamp->SetCastVolumetricShadow(false);
	const FLinearColor LampColor = AstrosolGameConfig::GetColor(TEXT("helmet_color"), AstrosolFlashlight::LampColor);
	const float LampEnergy = AstrosolGameConfig::GetFloat(TEXT("helmet_energy"), AstrosolFlashlight::LampEnergy);
	const float LampConeDeg = AstrosolGameConfig::GetFloat(TEXT("helmet_spot_angle"), AstrosolFlashlight::LampConeDeg);
	const float LampHardReachCm = AstrosolGameConfig::GetFloat(TEXT("helmet_cutoff"), 40.0f) * 100.0f;
	Lamp->SetLightColor(LampColor);
	Lamp->SetIntensityUnits(ELightUnits::Unitless);
	Lamp->SetIntensity(LampEnergy * AstrosolFlashlight::LampUnrealDefaultIntensity);
	Lamp->SetInnerConeAngle(LampConeDeg);
	Lamp->SetOuterConeAngle(LampConeDeg);
	Lamp->SetAttenuationRadius(LampHardReachCm);
	Lamp->SetSpecularScale(AstrosolFlashlight::LampSpecular);
	Lamp->SetUseTemperature(false);
	Lamp->bUseInverseSquaredFalloff = true;
	Lamp->IESTexture = nullptr;
	Lamp->LightFunctionMaterial = nullptr;
	Lamp->SetLightingChannels(true, false, false);
}

void UAstrosolFlashlightComponent::EnsureInteriorLamp()
{
	if (InteriorLamp)
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight interior owner"),
			TEXT("UAstrosolFlashlightComponent::EnsureInteriorLamp"),
			TEXT("Flashlight has no owner, so the interior helmet light cannot be created"));
		return;
	}

	InteriorLamp = NewObject<UPointLightComponent>(Owner, TEXT("HelmetInteriorLight"));
	if (!InteriorLamp)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight interior lamp"),
			TEXT("UAstrosolFlashlightComponent::EnsureInteriorLamp"),
			TEXT("Failed to create the interior helmet light"));
		return;
	}

	ConfigureInteriorLamp();
	InteriorLamp->RegisterComponent();
}

void UAstrosolFlashlightComponent::ConfigureInteriorLamp()
{
	if (!InteriorLamp)
	{
		return;
	}

	InteriorLamp->SetMobility(EComponentMobility::Movable);
	InteriorLamp->SetCastShadows(false);
	InteriorLamp->SetCastVolumetricShadow(false);
	InteriorLamp->SetLightColor(AstrosolFlashlight::InteriorColor);
	InteriorLamp->SetIntensityUnits(ELightUnits::Unitless);
	InteriorLamp->SetIntensity(AstrosolFlashlight::InteriorIntensity);
	InteriorLamp->SetAttenuationRadius(AstrosolFlashlight::InteriorReachCm);
	InteriorLamp->SetSpecularScale(0.05f);
	InteriorLamp->SetLightingChannels(false, true, false);
	InteriorLamp->SetVisibility(true);
	InteriorLamp->SetHiddenInGame(false);
}

void UAstrosolFlashlightComponent::AttachLampToCamera()
{
	if (!Lamp)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight lamp"),
			TEXT("UAstrosolFlashlightComponent::AttachLampToCamera"),
			TEXT("Flashlight spotlight is missing"));
		return;
	}

	AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(GetOwner());
	if (!Character)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight owner"),
			TEXT("UAstrosolFlashlightComponent::AttachLampToCamera"),
			TEXT("Flashlight owner is not an Astrosol character"));
		return;
	}

	UCameraComponent* Camera = Character->GetFirstPersonCamera();
	if (!Camera)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight camera"),
			TEXT("UAstrosolFlashlightComponent::AttachLampToCamera"),
			TEXT("First-person camera is missing, so the lamp cannot sit upper-right of the view"));
		return;
	}

	Lamp->AttachToComponent(Camera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Lamp->SetRelativeLocation(AstrosolFlashlight::LampOffsetCm);
	Lamp->SetRelativeRotation(FRotator::ZeroRotator);

	if (InteriorLamp)
	{
		InteriorLamp->AttachToComponent(Camera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		InteriorLamp->SetRelativeLocation(FVector::ZeroVector);
		InteriorLamp->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void UAstrosolFlashlightComponent::AttachToHelmet()
{
	EnsureLamp();
	EnsureInteriorLamp();
	if (!Lamp)
	{
		return;
	}

	AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(GetOwner());
	UAstrosolSuitComponent* Suit = Character ? Character->GetSuit() : nullptr;
	USkeletalMeshComponent* SocketMesh = Suit ? Suit->FindSocketMesh(AstrosolFlashlight::CameraSocket) : nullptr;
	if (!Suit || !Suit->IsReady() || !SocketMesh || !SocketMesh->DoesSocketExist(AstrosolFlashlight::CameraSocket))
	{
		if (!bMountedOnHelmet)
		{
			AttachLampToCamera();
		}
		return;
	}

	Lamp->AttachToComponent(
		SocketMesh,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		AstrosolFlashlight::CameraSocket);
	Lamp->SetRelativeLocation(AstrosolFlashlight::LampOffsetCm);
	Lamp->SetRelativeRotation(FRotator::ZeroRotator);
	bMountedOnHelmet = true;

	if (InteriorLamp)
	{
		UCameraComponent* Camera = Character->GetFirstPersonCamera();
		if (Camera)
		{
			InteriorLamp->AttachToComponent(Camera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			InteriorLamp->SetRelativeLocation(FVector::ZeroVector);
		}
	}
}

bool UAstrosolFlashlightComponent::CanTurnOn() const
{
	const AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(GetOwner());
	if (!Character)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight owner"),
			TEXT("UAstrosolFlashlightComponent::CanTurnOn"),
			TEXT("Flashlight owner is not an Astrosol character"));
		return false;
	}

	const UAstrosolSurvivalComponent* Survival = Character->GetSurvival();
	if (!Survival)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight survival"),
			TEXT("UAstrosolFlashlightComponent::CanTurnOn"),
			TEXT("Survival component is missing, so the lamp cannot read suit energy"));
		return false;
	}

	if (AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitEnergy))
	{
		return true;
	}

	return Survival->GetSuitEnergy() > 0.0f;
}

void UAstrosolFlashlightComponent::Toggle()
{
	EnsureLamp();
	AttachToHelmet();

	if (!bLampOn && !CanTurnOn())
	{
		return;
	}

	bLampOn = !bLampOn;
	ApplyLampState();
	PlayFlashlightCue();
}

void UAstrosolFlashlightComponent::ForceOff()
{
	if (!bLampOn)
	{
		return;
	}

	bLampOn = false;
	ApplyLampState();
}

void UAstrosolFlashlightComponent::ApplyLampState()
{
	if (!Lamp)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight lamp"),
			TEXT("UAstrosolFlashlightComponent::ApplyLampState"),
			TEXT("Flashlight spotlight is missing"));
		return;
	}

	if (bLampOn && !Lamp->IsRegistered())
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight lamp"),
			TEXT("UAstrosolFlashlightComponent::ApplyLampState"),
			TEXT("Flashlight spotlight is not registered, so the lamp cannot light the ground"));
	}

	if (bLampOn && Lamp->Intensity < 1.0f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFlashlight intensity"),
			TEXT("UAstrosolFlashlightComponent::ApplyLampState"),
			FString::Printf(TEXT("Flashlight intensity is %.3f, too low to light the ground"), Lamp->Intensity));
	}

	Lamp->SetVisibility(bLampOn);
	Lamp->SetHiddenInGame(!bLampOn);
}

void UAstrosolFlashlightComponent::PlayFlashlightCue()
{
	UAstrosolSoundBoard::PlayFlashlight(this);
}
