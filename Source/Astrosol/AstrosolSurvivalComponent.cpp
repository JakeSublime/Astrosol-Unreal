#include "AstrosolSurvivalComponent.h"

#include "Astrosol.h"
#include "AstrosolDevFlags.h"
#include "AstrosolSkyRig.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

namespace AstrosolSurvival
{
	constexpr float StepSeconds = 0.25f;
	constexpr float HungerDrain = 0.15f;
	constexpr float ThirstDrain = 0.22f;
	constexpr float OxygenDrain = 0.35f;
	constexpr float IntegrityLossRate = 0.02f;
	constexpr float IntegrityLeakBelow = 20.0f;
	constexpr float SunRads = 7.0f;
	constexpr float DoseGain = 0.10f;
	constexpr float DoseRecover = 0.20f;
	constexpr float DoseLightAt = 50.0f;
	constexpr float DoseHeavyAt = 80.0f;
	constexpr float DoseLightDps = 1.5f;
	constexpr float DoseHeavyDps = 8.0f;
	constexpr float DayExposureC = 170.0f;
	constexpr float NightExposureC = -160.0f;
	constexpr float CoreFollowRate = 0.0002f;
	constexpr float CoreRecoverMultiplier = 10.0f;
	constexpr float CoreNeutralC = 37.0f;
	constexpr float CoreSafeMinC = 33.0f;
	constexpr float CoreSafeMaxC = 41.0f;
	constexpr float CoreHeavyMinC = 30.0f;
	constexpr float CoreHeavyMaxC = 42.0f;
	constexpr float ThermalLightDps = 1.5f;
	constexpr float ThermalHeavyDps = 8.0f;
	constexpr float StarveDamage = 1.0f;
	constexpr float OxygenDamage = 4.0f;
	constexpr float SunLampDarkDeg = -4.0f;
	constexpr float SunLampFullDeg = 4.0f;
	constexpr float DevTempMinC = -50.0f;
	constexpr float DevTempMaxC = 80.0f;
}

UAstrosolSurvivalComponent::UAstrosolSurvivalComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAstrosolSurvivalComponent::BeginPlay()
{
	Super::BeginPlay();
	UpdateEnvironment();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			SurvivalTimer,
			this,
			&UAstrosolSurvivalComponent::StepSurvival,
			AstrosolSurvival::StepSeconds,
			true);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolSurvival timer"),
			TEXT("UAstrosolSurvivalComponent::BeginPlay"),
			TEXT("Survival component has no world for its timer"));
	}
}

void UAstrosolSurvivalComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SurvivalTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool UAstrosolSurvivalComponent::ConsumeSuitEnergy(float Amount)
{
	if (Amount <= 0.0f)
	{
		return true;
	}
	// Paused energy lets the spend succeed and does not change the charge.
	if (AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitEnergy))
	{
		return true;
	}
	if (SuitEnergy <= 0.0f)
	{
		return false;
	}
	SuitEnergy = FMath::Max(0.0f, SuitEnergy - Amount);
	return true;
}

void UAstrosolSurvivalComponent::RestoreHealth(float Amount)
{
	Health = FMath::Clamp(Health + Amount, 0.0f, 100.0f);
}

void UAstrosolSurvivalComponent::RestoreHunger(float Amount)
{
	Hunger = FMath::Clamp(Hunger + Amount, 0.0f, 100.0f);
}

void UAstrosolSurvivalComponent::RestoreThirst(float Amount)
{
	Thirst = FMath::Clamp(Thirst + Amount, 0.0f, 100.0f);
}

void UAstrosolSurvivalComponent::RestoreOxygen(float Amount)
{
	Oxygen = FMath::Clamp(Oxygen + Amount, 0.0f, 100.0f);
}

void UAstrosolSurvivalComponent::RestoreSuitEnergy(float Amount)
{
	SuitEnergy = FMath::Clamp(SuitEnergy + Amount, 0.0f, 100.0f);
}

void UAstrosolSurvivalComponent::RestoreSuitIntegrity(float Amount)
{
	SuitIntegrity = FMath::Clamp(SuitIntegrity + Amount, 0.0f, 100.0f);
}

float UAstrosolSurvivalComponent::GetDevStat(EAstrosolDevStat Stat) const
{
	switch (Stat)
	{
	case EAstrosolDevStat::Health: return Health;
	case EAstrosolDevStat::Hunger: return Hunger;
	case EAstrosolDevStat::Thirst: return Thirst;
	case EAstrosolDevStat::Oxygen: return Oxygen;
	case EAstrosolDevStat::SuitEnergy: return SuitEnergy;
	case EAstrosolDevStat::SuitIntegrity: return SuitIntegrity;
	case EAstrosolDevStat::Temperature: return CoreTempC;
	case EAstrosolDevStat::Radiation: return RadiationDose;
	default: return 0.0f;
	}
}

void UAstrosolSurvivalComponent::DevSetStat(EAstrosolDevStat Stat, float Value)
{
	switch (Stat)
	{
	case EAstrosolDevStat::Health:
		Health = FMath::Clamp(Value, 0.0f, 100.0f);
		break;
	case EAstrosolDevStat::Hunger:
		Hunger = FMath::Clamp(Value, 0.0f, 100.0f);
		break;
	case EAstrosolDevStat::Thirst:
		Thirst = FMath::Clamp(Value, 0.0f, 100.0f);
		break;
	case EAstrosolDevStat::Oxygen:
		Oxygen = FMath::Clamp(Value, 0.0f, 100.0f);
		break;
	case EAstrosolDevStat::SuitEnergy:
		SuitEnergy = FMath::Clamp(Value, 0.0f, 100.0f);
		break;
	case EAstrosolDevStat::SuitIntegrity:
		SuitIntegrity = FMath::Clamp(Value, 0.0f, 100.0f);
		break;
	case EAstrosolDevStat::Temperature:
		CoreTempC = FMath::Clamp(Value, AstrosolSurvival::DevTempMinC, AstrosolSurvival::DevTempMaxC);
		break;
	case EAstrosolDevStat::Radiation:
		RadiationDose = FMath::Clamp(Value, 0.0f, 100.0f);
		break;
	default:
		AstrosolLogFailure(
			TEXT("AstrosolSurvival set stat"),
			TEXT("UAstrosolSurvivalComponent::DevSetStat"),
			TEXT("Unknown cheat stat"));
		break;
	}
}

void UAstrosolSurvivalComponent::DevRefillStat(EAstrosolDevStat Stat)
{
	switch (Stat)
	{
	case EAstrosolDevStat::Temperature:
		DevSetStat(Stat, AstrosolSurvival::CoreNeutralC);
		break;
	case EAstrosolDevStat::Radiation:
		DevSetStat(Stat, 0.0f);
		break;
	case EAstrosolDevStat::Health:
	case EAstrosolDevStat::Hunger:
	case EAstrosolDevStat::Thirst:
	case EAstrosolDevStat::Oxygen:
	case EAstrosolDevStat::SuitEnergy:
	case EAstrosolDevStat::SuitIntegrity:
		DevSetStat(Stat, 100.0f);
		break;
	default:
		AstrosolLogFailure(
			TEXT("AstrosolSurvival refill"),
			TEXT("UAstrosolSurvivalComponent::DevRefillStat"),
			TEXT("Unknown cheat stat"));
		break;
	}
}

void UAstrosolSurvivalComponent::DevEmptyStat(EAstrosolDevStat Stat)
{
	if (Stat == EAstrosolDevStat::Temperature)
	{
		return;
	}
	if (Stat == EAstrosolDevStat::Radiation)
	{
		DevSetStat(Stat, 100.0f);
		return;
	}
	DevSetStat(Stat, 0.0f);
}

void UAstrosolSurvivalComponent::DevRefillAll()
{
	for (int32 Index = 0; Index < AstrosolDevFlags::StatCount; ++Index)
	{
		DevRefillStat(static_cast<EAstrosolDevStat>(Index));
	}
}

void UAstrosolSurvivalComponent::DevEmptyAll()
{
	for (int32 Index = 0; Index < AstrosolDevFlags::StatCount; ++Index)
	{
		DevEmptyStat(static_cast<EAstrosolDevStat>(Index));
	}
}

float UAstrosolSurvivalComponent::TierDamage(bool bSafe, bool bLight, float LightDps, float HeavyDps)
{
	if (bSafe)
	{
		return 0.0f;
	}
	return bLight ? LightDps : HeavyDps;
}

void UAstrosolSurvivalComponent::StepSurvival()
{
	const float Dt = AstrosolSurvival::StepSeconds;
	UpdateEnvironment();

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Hunger))
	{
		Hunger = FMath::Max(0.0f, Hunger - AstrosolSurvival::HungerDrain * Dt);
	}
	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Thirst))
	{
		Thirst = FMath::Max(0.0f, Thirst - AstrosolSurvival::ThirstDrain * Dt);
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Oxygen))
	{
		float OxygenRate = AstrosolSurvival::OxygenDrain;
		if (SuitIntegrity < AstrosolSurvival::IntegrityLeakBelow)
		{
			OxygenRate *= 2.0f;
		}
		Oxygen = FMath::Max(0.0f, Oxygen - OxygenRate * Dt);
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Radiation))
	{
		RadiationDose += RadsPerSecond * AstrosolSurvival::DoseGain * Dt;
		RadiationDose -= AstrosolSurvival::DoseRecover * Dt;
		RadiationDose = FMath::Clamp(RadiationDose, 0.0f, 100.0f);
	}

	if (RadsPerSecond > 0.0f && !AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitIntegrity))
	{
		SuitIntegrity = FMath::Max(0.0f, SuitIntegrity - AstrosolSurvival::IntegrityLossRate * Dt);
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Temperature))
	{
		const float Gap = ExposureTempC - CoreTempC;
		float Follow = AstrosolSurvival::CoreFollowRate;
		const bool bTowardNeutral =
			(CoreTempC < AstrosolSurvival::CoreNeutralC && Gap > 0.0f)
			|| (CoreTempC > AstrosolSurvival::CoreNeutralC && Gap < 0.0f);
		if (bTowardNeutral)
		{
			Follow *= AstrosolSurvival::CoreRecoverMultiplier;
		}
		const float NextCore = CoreTempC + Gap * Follow * Dt;
		if (CoreTempC < AstrosolSurvival::CoreNeutralC && NextCore >= AstrosolSurvival::CoreNeutralC)
		{
			CoreTempC = AstrosolSurvival::CoreNeutralC;
		}
		else if (CoreTempC > AstrosolSurvival::CoreNeutralC && NextCore <= AstrosolSurvival::CoreNeutralC)
		{
			CoreTempC = AstrosolSurvival::CoreNeutralC;
		}
		else
		{
			CoreTempC = NextCore;
		}
	}

	float Damage = 0.0f;
	// A paused need does not drain and does not kill from sitting empty.
	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Hunger) && Hunger <= 0.0f)
	{
		Damage += AstrosolSurvival::StarveDamage * Dt;
	}
	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Thirst) && Thirst <= 0.0f)
	{
		Damage += AstrosolSurvival::StarveDamage * Dt;
	}
	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Oxygen) && Oxygen <= 0.0f)
	{
		Damage += AstrosolSurvival::OxygenDamage * Dt;
	}
	Damage += TierDamage(
		RadiationDose < AstrosolSurvival::DoseLightAt,
		RadiationDose <= AstrosolSurvival::DoseHeavyAt,
		AstrosolSurvival::DoseLightDps,
		AstrosolSurvival::DoseHeavyDps) * Dt;
	Damage += TierDamage(
		CoreTempC >= AstrosolSurvival::CoreSafeMinC && CoreTempC <= AstrosolSurvival::CoreSafeMaxC,
		CoreTempC >= AstrosolSurvival::CoreHeavyMinC && CoreTempC <= AstrosolSurvival::CoreHeavyMaxC,
		AstrosolSurvival::ThermalLightDps,
		AstrosolSurvival::ThermalHeavyDps) * Dt;

	if (Damage > 0.0f && !AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Health))
	{
		Health = FMath::Max(0.0f, Health - Damage);
	}
}

void UAstrosolSurvivalComponent::UpdateEnvironment()
{
	if (const AActor* Owner = GetOwner())
	{
		ElevationMeters = Owner->GetActorLocation().Z / 100.0f;
	}

	const float SunFactor = SunElevationFactor();
	ExposureTempC = FMath::Lerp(AstrosolSurvival::NightExposureC, AstrosolSurvival::DayExposureC, SunFactor);
	RadsPerSecond = AstrosolSurvival::SunRads * SunFactor;
}

float UAstrosolSurvivalComponent::SunElevationFactor() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSurvival sun"),
			TEXT("UAstrosolSurvivalComponent::SunElevationFactor"),
			TEXT("Survival component has no world"));
		return 0.0f;
	}

	for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
	{
		const float ElevationDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(It->GetSunDirection().Z, -1.0f, 1.0f)));
		if (ElevationDeg <= AstrosolSurvival::SunLampDarkDeg)
		{
			return 0.0f;
		}
		if (ElevationDeg >= AstrosolSurvival::SunLampFullDeg)
		{
			return 1.0f;
		}
		return (ElevationDeg - AstrosolSurvival::SunLampDarkDeg)
			/ (AstrosolSurvival::SunLampFullDeg - AstrosolSurvival::SunLampDarkDeg);
	}

	AstrosolLogFailure(
		TEXT("AstrosolSurvival sun"),
		TEXT("UAstrosolSurvivalComponent::SunElevationFactor"),
		TEXT("No sky rig was found for sun elevation"));
	return 0.0f;
}
