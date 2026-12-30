#include "AstrosolConverterBeam.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace AstrosolBeam
{
	const TCHAR* MeshPath = TEXT("/Game/Astrosol/Equipment/MatterConverter/Beam/SM_ConverterBeam.SM_ConverterBeam");
	const TCHAR* MaterialPath = TEXT("/Game/Astrosol/Equipment/MatterConverter/Beam/M_ConverterBeam.M_ConverterBeam");
	const FName BeamParam(TEXT("Beam"));
	const FName CamParam(TEXT("Cam"));
	const FName FlowParam(TEXT("Flow"));
	const FName SurfParam(TEXT("Surf"));
	const FName LookParam(TEXT("Look"));
	const FName TintParam(TEXT("Tint"));
	const FName RingParam(TEXT("Ring"));
	constexpr float PlaceRingCm = 24.0f;

	constexpr float FadeInSeconds = 0.06f;
	constexpr float FadeOutSeconds = 0.12f;
	constexpr float ReachSeconds = 0.08f;
	// Above the dust and below the visor.
	constexpr int32 SortPriority = 8;

	FLinearColor Pack(const FVector& V, float W)
	{
		return FLinearColor(static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z), W);
	}
}

UAstrosolConverterBeam* UAstrosolConverterBeam::Create(AActor* Owner)
{
	using namespace AstrosolBeam;
	if (!Owner)
	{
		AstrosolLogFailure(TEXT("AstrosolConverterBeam owner"), TEXT("UAstrosolConverterBeam::Create"), TEXT("No owner was given for the beam"));
		return nullptr;
	}
	UStaticMesh* Asset = LoadObject<UStaticMesh>(nullptr, MeshPath);
	UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (!Asset || !Look)
	{
		AstrosolLogFailure(
			TEXT("AstrosolConverterBeam asset"),
			TEXT("UAstrosolConverterBeam::Create"),
			FString::Printf(TEXT("Missing %s, so the converter beam cannot show"), Asset ? MaterialPath : MeshPath));
		return nullptr;
	}

	UAstrosolConverterBeam* Beam = NewObject<UAstrosolConverterBeam>(Owner, TEXT("MatterBeam"));
	Beam->SetupAttachment(Owner->GetRootComponent());
	Beam->SetUsingAbsoluteLocation(true);
	Beam->SetUsingAbsoluteRotation(true);
	Beam->SetUsingAbsoluteScale(true);
	Beam->RegisterComponent();
	Beam->SetWorldTransform(FTransform::Identity);

	Beam->Brightness = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("beam_brightness"), 1.0f), 0.0f, 10.0f);
	Beam->Width = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("beam_width"), 1.0f), 0.2f, 5.0f);
	Beam->PulseSpeed = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("beam_pulse_speed"), 1.1f), 0.0f, 20.0f) * 100.0f;
	Beam->LightStrength = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("beam_light"), 6.0f), 0.0f, 200.0f);
	const FLinearColor Tint = AstrosolGameConfig::GetColor(TEXT("beam_color"), FLinearColor(0.04f, 0.32f, 1.0f, 1.0f));

	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Owner, TEXT("MatterBeamMesh"));
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(Asset);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->SetAffectDistanceFieldLighting(false);
	Mesh->SetAffectDynamicIndirectLighting(false);
	Mesh->SetReceivesDecals(false);
	Mesh->SetVisibleInRayTracing(false);
	Mesh->bUseAsOccluder = false;
	Mesh->SetTranslucentSortPriority(SortPriority);
	Mesh->SetVisibility(false);
	Mesh->SetupAttachment(Beam);
	Mesh->RegisterComponent();
	Beam->Mesh = Mesh;
	Beam->Material = Mesh->CreateDynamicMaterialInstance(0, Look);
	if (!Beam->Material)
	{
		AstrosolLogFailure(TEXT("AstrosolConverterBeam material"), TEXT("UAstrosolConverterBeam::Create"), TEXT("The beam material could not be made dynamic"));
		Mesh->DestroyComponent();
		Beam->DestroyComponent();
		return nullptr;
	}
	Beam->Material->SetVectorParameterValue(TintParam, Tint);
	Beam->RingStartCm = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("beam_ring_start_cm"), 6.0f), 1.0f, 300.0f);
	Beam->RingFullCm = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("beam_ring_full_cm"), 40.0f), 1.0f, 300.0f);

	if (Beam->LightStrength > 0.0f)
	{
		UPointLightComponent* Glow = NewObject<UPointLightComponent>(Owner, TEXT("MatterBeamLight"));
		Glow->SetMobility(EComponentMobility::Movable);
		Glow->SetIntensityUnits(ELightUnits::Unitless);
		Glow->bUseInverseSquaredFalloff = false;
		Glow->SetLightFalloffExponent(4.0f);
		Glow->SetAttenuationRadius(220.0f);
		Glow->SetLightColor(FMath::Lerp(Tint, FLinearColor::White, 0.15f));
		Glow->SetIntensity(0.0f);
		Glow->SetCastShadows(false);
		Glow->SetCastVolumetricShadow(false);
		Glow->SetSpecularScale(0.3f);
		Glow->SetVisibility(false);
		Glow->SetupAttachment(Beam);
		Glow->RegisterComponent();
		Beam->Glow = Glow;
	}
	return Beam;
}

void UAstrosolConverterBeam::Show(const FShot& Shot, float DeltaTime)
{
	using namespace AstrosolBeam;
	if (!bShown)
	{
		Reach = 0.0f;
		Fade = 0.0f;
		SetShown(true);
	}
	Last = Shot;
	Fade = FMath::Min(Fade + DeltaTime / FadeInSeconds, 1.0f);
	Reach = FMath::Min(Reach + DeltaTime / ReachSeconds, 1.0f);
	// Wrapping now and then keeps the shader's noise precise.
	Clock = FMath::Fmod(Clock + DeltaTime, 600.0f);
	Apply();
}

void UAstrosolConverterBeam::Release(float DeltaTime)
{
	if (!bShown)
	{
		return;
	}
	Fade -= DeltaTime / AstrosolBeam::FadeOutSeconds;
	if (Fade <= 0.0f)
	{
		Fade = 0.0f;
		SetShown(false);
		return;
	}
	Clock = FMath::Fmod(Clock + DeltaTime, 600.0f);
	Apply();
}

void UAstrosolConverterBeam::Apply()
{
	using namespace AstrosolBeam;
	SetWorldLocation(Last.From);
	const FVector Span = Last.To - Last.From;
	const FVector Normal = Last.Normal.IsNearlyZero() ? -Span.GetSafeNormal() : Last.Normal;
	const float Eased = 1.0f - FMath::Square(1.0f - Reach);
	Material->SetVectorParameterValue(BeamParam, Pack(Span, static_cast<float>(Span.Size())));
	Material->SetVectorParameterValue(CamParam, Pack(Last.Eye - Last.From, Width));
	Material->SetVectorParameterValue(FlowParam, FLinearColor(Clock, Last.bTake ? -1.0f : 1.0f, Fade, Last.bHit ? 1.0f : 0.0f));
	Material->SetVectorParameterValue(SurfParam, Pack(Normal, Last.Heat));
	const float RingCm = Last.bTake ? FMath::Lerp(RingStartCm, RingFullCm, FMath::Clamp(Last.Heat, 0.0f, 1.0f)) : PlaceRingCm * Width;
	Material->SetVectorParameterValue(RingParam, FLinearColor(RingCm, 0.0f, 0.0f, 0.0f));
	Material->SetVectorParameterValue(LookParam, FLinearColor(Brightness, Eased, PulseSpeed, 0.0f));

	if (Glow)
	{
		Glow->SetVisibility(Last.bHit);
		if (Last.bHit)
		{
			const float Flicker = 0.9f + 0.1f * FMath::PerlinNoise1D(Clock * 9.0f);
			Glow->SetWorldLocation(Last.To + Normal * 25.0 - Span.GetSafeNormal() * 10.0);
			Glow->SetIntensity(LightStrength * Fade * Eased * Flicker * (0.8f + 0.4f * Last.Heat));
		}
	}
}

void UAstrosolConverterBeam::SetShown(bool bInShown)
{
	bShown = bInShown;
	Mesh->SetVisibility(bInShown);
	if (Glow && !bInShown)
	{
		Glow->SetVisibility(false);
	}
}
