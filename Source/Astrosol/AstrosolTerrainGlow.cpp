#include "AstrosolTerrainGlow.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolDropPod.h"
#include "AstrosolFlashlightComponent.h"
#include "AstrosolGameConfig.h"
#include "AstrosolSkyRig.h"
#include "AstrosolTerrainShadow.h"
#include "Camera/CameraComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

namespace AstrosolTerrainGlow
{
	const TCHAR* MaterialPath = TEXT("/Game/Astrosol/Sky/Materials/M_TerrainGlow.M_TerrainGlow");
	constexpr int32 ExcludeStencil = 1;
	constexpr float MaskPeriodSeconds = 0.5f;
	constexpr float HideAmount = 0.001f;
	constexpr float FlashlightSkipCm = 4000.0f;
	constexpr float UndergroundMarginCm = 80.0f;

	void EnsureCustomDepthStencil()
	{
		if (IConsoleVariable* CustomDepth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth")))
		{
			if (CustomDepth->GetInt() != 3)
			{
				CustomDepth->Set(3, ECVF_SetByProjectSetting);
			}
		}
	}
}

UAstrosolTerrainGlowComponent::UAstrosolTerrainGlowComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAstrosolTerrainGlowComponent::BeginPlay()
{
	Super::BeginPlay();
	ReadConfig();
	AstrosolTerrainGlow::EnsureCustomDepthStencil();
	if (IConsoleVariable* CustomDepth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth")))
	{
		if (CustomDepth->GetInt() != 3 && !bLoggedCustomDepth)
		{
			bLoggedCustomDepth = true;
			AstrosolLogFailure(
				TEXT("AstrosolTerrainGlow custom depth"),
				TEXT("UAstrosolTerrainGlowComponent::BeginPlay"),
				TEXT("r.CustomDepth is not 3, so suit and drop-pod masks cannot write stencil"));
		}
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		bEnabled = false;
		return;
	}

	EnsureMaterial();
	BindExposure();
	DiscoverMaskedPrimitives();
	World->GetTimerManager().SetTimer(
		MaskTimer,
		this,
		&UAstrosolTerrainGlowComponent::DiscoverMaskedPrimitives,
		AstrosolTerrainGlow::MaskPeriodSeconds,
		true);
}

void UAstrosolTerrainGlowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MaskTimer);
	}
	SetPassWeight(0.0f);
	Super::EndPlay(EndPlayReason);
}

void UAstrosolTerrainGlowComponent::ReadConfig()
{
	Strength = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("terrain_glow_strength"), 0.14f), 0.0f);
	Spread = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("terrain_glow_spread"), 0.008f), 0.001f, 0.04f);
	Threshold = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("terrain_glow_threshold"), 1.15f), 0.0f);
	ShadeFactor = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("terrain_glow_shade_factor"), 0.2f), 0.0f, 1.0f);
	bEnabled = Strength > 0.0f;
}

void UAstrosolTerrainGlowComponent::EnsureMaterial()
{
	GlowMaterial = LoadObject<UMaterialInterface>(nullptr, AstrosolTerrainGlow::MaterialPath);
	if (!GlowMaterial)
	{
		if (!bLoggedMissingMaterial)
		{
			bLoggedMissingMaterial = true;
			AstrosolLogFailure(
				TEXT("AstrosolTerrainGlow material"),
				TEXT("UAstrosolTerrainGlowComponent::EnsureMaterial"),
				TEXT("M_TerrainGlow failed to load, so sunlit terrain glow is off"));
		}
		bEnabled = false;
		return;
	}

	GlowMid = UMaterialInstanceDynamic::Create(GlowMaterial, this);
	if (!GlowMid)
	{
		if (!bLoggedMissingMaterial)
		{
			bLoggedMissingMaterial = true;
			AstrosolLogFailure(
				TEXT("AstrosolTerrainGlow material"),
				TEXT("UAstrosolTerrainGlowComponent::EnsureMaterial"),
				TEXT("M_TerrainGlow dynamic instance failed to create"));
		}
		bEnabled = false;
	}
}

void UAstrosolTerrainGlowComponent::BindExposure()
{
	if (AAstrosolSkyRig* Rig = Cast<AAstrosolSkyRig>(GetOwner()))
	{
		Exposure = Rig->FindComponentByClass<UPostProcessComponent>();
	}
	if (!Exposure && !bLoggedMissingExposure)
	{
		bLoggedMissingExposure = true;
		AstrosolLogFailure(
			TEXT("AstrosolTerrainGlow exposure"),
			TEXT("UAstrosolTerrainGlowComponent::BindExposure"),
			TEXT("Sky exposure component is missing, so the terrain glow pass cannot bind"));
	}
}

void UAstrosolTerrainGlowComponent::SetPassWeight(float Weight)
{
	if (!Exposure || !GlowMid)
	{
		return;
	}

	const bool bWantOn = Weight > 0.0f;
	if (bWantOn == bPassOn)
	{
		return;
	}

	if (bWantOn)
	{
		Exposure->AddOrUpdateBlendable(GlowMid, 1.0f);
		bPassOn = true;
	}
	else
	{
		Exposure->Settings.RemoveBlendable(GlowMid);
		bPassOn = false;
	}
}

void UAstrosolTerrainGlowComponent::WriteParams(float Amount, float Aspect, const FVector& TowardSun, bool bFlashlightSkip)
{
	if (!GlowMid)
	{
		return;
	}

	if (LastAmount < 0.0f)
	{
		GlowMid->SetScalarParameterValue(TEXT("Spread"), Spread);
		GlowMid->SetScalarParameterValue(TEXT("Threshold"), Threshold);
	}
	if (!FMath::IsNearlyEqual(Amount, LastAmount))
	{
		GlowMid->SetScalarParameterValue(TEXT("GlowAmount"), Amount);
		LastAmount = Amount;
	}
	if (!FMath::IsNearlyEqual(Aspect, LastAspect))
	{
		GlowMid->SetScalarParameterValue(TEXT("Aspect"), Aspect);
		LastAspect = Aspect;
	}
	const float Flash = bFlashlightSkip ? 1.0f : 0.0f;
	if (!FMath::IsNearlyEqual(Flash, LastFlashlight))
	{
		GlowMid->SetScalarParameterValue(TEXT("FlashlightOn"), Flash);
		GlowMid->SetScalarParameterValue(
			TEXT("FlashlightSkipCm"),
			AstrosolGameConfig::GetFloat(TEXT("helmet_cutoff"), AstrosolTerrainGlow::FlashlightSkipCm / 100.0f) * 100.0f);
		LastFlashlight = Flash;
	}
	if (!TowardSun.Equals(LastTowardSun, 0.0001f))
	{
		GlowMid->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(TowardSun.X, TowardSun.Y, TowardSun.Z, 0.0f));
		LastTowardSun = TowardSun;
	}
}

float UAstrosolTerrainGlowComponent::CurrentAspect() const
{
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		int32 SizeX = 0;
		int32 SizeY = 0;
		PC->GetViewportSize(SizeX, SizeY);
		if (SizeX > 0 && SizeY > 0)
		{
			return static_cast<float>(SizeX) / static_cast<float>(SizeY);
		}
	}
	return 1.777f;
}

void UAstrosolTerrainGlowComponent::UpdateGlow(float SunAmount, float ShadeMul, const FVector& TowardSun)
{
	if (!bEnabled || !GlowMid)
	{
		SetPassWeight(0.0f);
		return;
	}

	const float Amount = FMath::Clamp(SunAmount, 0.0f, 1.0f) * FMath::Clamp(ShadeMul, 0.0f, 1.0f) * Strength;
	if (Amount <= AstrosolTerrainGlow::HideAmount)
	{
		SetPassWeight(0.0f);
		return;
	}

	bool bFlashlightOn = false;
	if (AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (UAstrosolFlashlightComponent* Lamp = Character->GetFlashlight())
		{
			bFlashlightOn = Lamp->IsOn();
		}
	}

	WriteParams(Amount, CurrentAspect(), TowardSun.GetSafeNormal(), bFlashlightOn && bCameraUnderground);
	SetPassWeight(1.0f);
}

bool UAstrosolTerrainGlowComponent::IsExcludedActor(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}
	if (Actor->IsA(AAstrosolCharacter::StaticClass()) || Actor->IsA(AAstrosolDropPod::StaticClass()))
	{
		return true;
	}

	const FString ClassName = Actor->GetClass()->GetName();
	return ClassName.Contains(TEXT("Item")) || ClassName.Contains(TEXT("Pickup"));
}

bool UAstrosolTerrainGlowComponent::IsTranslucentOnly(const UPrimitiveComponent* Prim) const
{
	if (!Prim)
	{
		return true;
	}

	const int32 Num = Prim->GetNumMaterials();
	if (Num <= 0)
	{
		return false;
	}

	bool bSawMaterial = false;
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const UMaterialInterface* Mat = Prim->GetMaterial(Index);
		if (!Mat)
		{
			continue;
		}
		bSawMaterial = true;
		const EBlendMode Blend = Mat->GetBlendMode();
		if (Blend == BLEND_Opaque || Blend == BLEND_Masked)
		{
			return false;
		}
	}
	return bSawMaterial;
}

void UAstrosolTerrainGlowComponent::TagPrimitive(UPrimitiveComponent* Prim)
{
	if (!Prim || IsTranslucentOnly(Prim))
	{
		return;
	}
	if (!Prim->bRenderCustomDepth || Prim->CustomDepthStencilValue != AstrosolTerrainGlow::ExcludeStencil)
	{
		Prim->SetRenderCustomDepth(true);
		Prim->SetCustomDepthStencilValue(AstrosolTerrainGlow::ExcludeStencil);
	}
}

void UAstrosolTerrainGlowComponent::UpdateUnderground()
{
	bCameraUnderground = false;

	AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Character)
	{
		return;
	}

	FVector CameraCm = Character->GetActorLocation();
	if (UCameraComponent* Camera = Character->GetFirstPersonCamera())
	{
		CameraCm = Camera->GetComponentLocation();
	}

	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	const UAstrosolTerrainShadowComponent* Shadow = Owner->FindComponentByClass<UAstrosolTerrainShadowComponent>();
	if (!Shadow)
	{
		if (!bLoggedMissingHeights)
		{
			bLoggedMissingHeights = true;
			AstrosolLogFailure(
				TEXT("AstrosolTerrainGlow heights"),
				TEXT("UAstrosolTerrainGlowComponent::UpdateUnderground"),
				TEXT("Terrain shadow component is missing, so the flashlight skip stays off"));
		}
		return;
	}

	TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> Heights = Shadow->GetHeights();
	if (!Heights || Heights->Size < 2 || Heights->Values.Num() != Heights->Size * Heights->Size)
	{
		return;
	}

	const FVector3f Grid = Heights->ToGrid(CameraCm);
	if (!Heights->Contains(Grid.X, Grid.Y))
	{
		return;
	}

	const float SurfaceZ = Heights->Origin.Z + Heights->Sample(Grid.X, Grid.Y);
	bCameraUnderground = CameraCm.Z < SurfaceZ - AstrosolTerrainGlow::UndergroundMarginCm;
}

void UAstrosolTerrainGlowComponent::DiscoverMaskedPrimitives()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UpdateUnderground();

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsExcludedActor(Actor))
		{
			continue;
		}

		TArray<UPrimitiveComponent*> Prims;
		Actor->GetComponents<UPrimitiveComponent>(Prims);
		for (UPrimitiveComponent* Prim : Prims)
		{
			TagPrimitive(Prim);
		}
	}
}
