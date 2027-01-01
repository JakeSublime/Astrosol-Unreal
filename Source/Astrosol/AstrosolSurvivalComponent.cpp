#include "AstrosolSurvivalComponent.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolDevFlags.h"
#include "AstrosolFlashlightComponent.h"
#include "AstrosolRoom.h"
#include "AstrosolShelter.h"
#include "AstrosolSkyRig.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSuitComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

namespace AstrosolSurvival
{
	constexpr float StepSeconds = 0.25f;
	constexpr float IntegrityLeakBelow = 20.0f;
	constexpr float DevTempMinC = -50.0f;
	constexpr float DevTempMaxC = 80.0f;

	float HungerDrain() { return AstrosolGameConfig::GetFloat(TEXT("hunger_drain"), 0.075f); }
	float ThirstDrain() { return AstrosolGameConfig::GetFloat(TEXT("thirst_drain"), 0.11f); }
	float OxygenDrain() { return AstrosolGameConfig::GetFloat(TEXT("oxygen_drain"), 0.175f); }
	float IntegrityLossRate() { return AstrosolGameConfig::GetFloat(TEXT("suit_integrity_loss_rate"), 0.01f); }
	float FlashlightDrain() { return AstrosolGameConfig::GetFloat(TEXT("helmet_energy_drain"), 0.01f); }
	float SprintDrainMultiplier() { return AstrosolGameConfig::GetFloat(TEXT("sprint_drain_multiplier"), 1.5f); }
	float FallSpeedThresholdCms() { return AstrosolGameConfig::GetFloat(TEXT("fall_speed_threshold"), 9.0f) * 100.0f; }
	float FallDamagePerMeter() { return AstrosolGameConfig::GetFloat(TEXT("fall_damage_scale"), 4.0f); }
	float SuitIntegrityDamageFraction() { return AstrosolGameConfig::GetFloat(TEXT("suit_integrity_damage_fraction"), 0.05f); }
	float SunRads() { return AstrosolGameConfig::GetFloat(TEXT("sun_rads"), 7.0f); }
	float GiantRads() { return AstrosolGameConfig::GetFloat(TEXT("giant_rads"), 2.3f); }
	float GiantWarmthC() { return AstrosolGameConfig::GetFloat(TEXT("giant_warmth"), 12.0f); }
	float DoseGain() { return AstrosolGameConfig::GetFloat(TEXT("dose_gain_per_rad"), 0.05f); }
	float DoseRecover() { return AstrosolGameConfig::GetFloat(TEXT("dose_recover_per_sec"), 0.10f); }
	float DoseGainFromRads() { return AstrosolGameConfig::GetFloat(TEXT("dose_gain_from_rads"), 0.5f); }
	float DoseRecoverBelowRads() { return AstrosolGameConfig::GetFloat(TEXT("dose_recover_below_rads"), 0.1f); }
	float DoseLightAt() { return AstrosolGameConfig::GetFloat(TEXT("dose_light_at"), 50.0f); }
	float DoseHeavyAt() { return AstrosolGameConfig::GetFloat(TEXT("dose_heavy_at"), 80.0f); }
	float DoseLightDps() { return AstrosolGameConfig::GetFloat(TEXT("dose_light_dps"), 1.5f); }
	float DoseHeavyDps() { return AstrosolGameConfig::GetFloat(TEXT("dose_heavy_dps"), 8.0f); }
	float DayExposureC() { return AstrosolGameConfig::GetFloat(TEXT("sunlit_c"), 170.0f); }
	float NightExposureC() { return AstrosolGameConfig::GetFloat(TEXT("night_c"), -160.0f); }
	float CoreFollowRate() { return AstrosolGameConfig::GetFloat(TEXT("core_follow_rate"), 0.0000667f); }
	float CoreRecoverMultiplier() { return AstrosolGameConfig::GetFloat(TEXT("core_recover_multiplier"), 10.0f); }
	float ClimateRecoverRate() { return AstrosolGameConfig::GetFloat(TEXT("climate_recover_rate"), 0.1f); }
	float ClimateEnergyPer100C() { return AstrosolGameConfig::GetFloat(TEXT("climate_energy_per_100c"), 0.05f); }
	float CoreNeutralC() { return AstrosolGameConfig::GetFloat(TEXT("core_neutral"), 37.0f); }
	float CoreSafeMinC() { return AstrosolGameConfig::GetFloat(TEXT("core_safe_min"), 33.0f); }
	float CoreSafeMaxC() { return AstrosolGameConfig::GetFloat(TEXT("core_safe_max"), 41.0f); }
	float CoreHeavyMinC() { return AstrosolGameConfig::GetFloat(TEXT("core_heavy_min"), 30.0f); }
	float CoreHeavyMaxC() { return AstrosolGameConfig::GetFloat(TEXT("core_heavy_max"), 42.0f); }
	float ThermalLightDps() { return AstrosolGameConfig::GetFloat(TEXT("thermal_light_dps"), 1.5f); }
	float ThermalHeavyDps() { return AstrosolGameConfig::GetFloat(TEXT("thermal_heavy_dps"), 8.0f); }
	constexpr float StarveDamage = 1.0f;
	constexpr float OxygenDamage = 4.0f;
}

UAstrosolSurvivalComponent::UAstrosolSurvivalComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAstrosolSurvivalComponent::BeginPlay()
{
	Super::BeginPlay();
	Shelter = MakeUnique<FAstrosolShelter>();
	Shelter->Start(GetWorld(), GetOwner());
	UpdateEnvironment();

	if (AstrosolGameConfig::GetInt(TEXT("climate_starts_on"), 0) != 0)
	{
		SetClimateControl(true);
	}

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
	if (Shelter)
	{
		Shelter->Stop();
		Shelter.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void UAstrosolSurvivalComponent::ApplyHitDamage(float Amount)
{
	if (Amount <= 0.0f)
	{
		return;
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Health))
	{
		Health = FMath::Max(0.0f, Health - Amount);
	}

	UAstrosolSoundBoard::PlayDamage(this);
}

void UAstrosolSurvivalComponent::ApplyFallDamage(float DownwardSpeedCms)
{
	if (DownwardSpeedCms <= AstrosolSurvival::FallSpeedThresholdCms())
	{
		return;
	}

	const float ExcessMeters = (DownwardSpeedCms - AstrosolSurvival::FallSpeedThresholdCms()) / 100.0f;
	const float Amount = ExcessMeters * AstrosolSurvival::FallDamagePerMeter();
	if (Amount <= 0.0f)
	{
		return;
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Health))
	{
		Health = FMath::Max(0.0f, Health - Amount);
	}
	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitIntegrity))
	{
		SuitIntegrity = FMath::Max(0.0f, SuitIntegrity - Amount * AstrosolSurvival::SuitIntegrityDamageFraction());
	}
	UAstrosolSoundBoard::PlayDamage(this);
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

void UAstrosolSurvivalComponent::RestoreHydrogen(float Amount)
{
	Hydrogen = FMath::Clamp(Hydrogen + Amount, 0.0f, 100.0f);
}

void UAstrosolSurvivalComponent::SetHydrogenCapacitySeconds(float Seconds)
{
	if (!FMath::IsFinite(Seconds) || Seconds <= 0.0f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSurvival hydrogen capacity"),
			TEXT("UAstrosolSurvivalComponent::SetHydrogenCapacitySeconds"),
			FString::Printf(TEXT("Hydrogen tank capacity %.3f s is not usable"), Seconds));
		return;
	}
	HydrogenCapacitySeconds = Seconds;
}

float UAstrosolSurvivalComponent::DrawHydrogenSeconds(float Seconds)
{
	if (Seconds <= 0.0f)
	{
		return 0.0f;
	}
	// Paused hydrogen still reports the requested burn and does not empty the tank.
	if (AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Hydrogen))
	{
		return Seconds;
	}
	if (HydrogenCapacitySeconds <= 0.0f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSurvival hydrogen draw"),
			TEXT("UAstrosolSurvivalComponent::DrawHydrogenSeconds"),
			TEXT("Hydrogen tank capacity is 0, so no burn seconds can be drawn"));
		return 0.0f;
	}

	const float AvailableSeconds = Hydrogen * 0.01f * HydrogenCapacitySeconds;
	const float Drawn = FMath::Min(Seconds, AvailableSeconds);
	Hydrogen = FMath::Clamp(Hydrogen - (Drawn / HydrogenCapacitySeconds) * 100.0f, 0.0f, 100.0f);
	return Drawn;
}

void UAstrosolSurvivalComponent::SetClimateControl(bool bOn)
{
	if (!bOn)
	{
		bClimateControl = false;
		return;
	}
	if (SuitEnergy <= 0.0f && !AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitEnergy))
	{
		return;
	}
	bClimateControl = true;
}

float UAstrosolSurvivalComponent::GetClimateEnergyPerSecond() const
{
	return AstrosolSurvival::ClimateEnergyPer100C() * FMath::Abs(ExposureTempC - CoreTempC) / 100.0f;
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
	case EAstrosolDevStat::Hydrogen: return Hydrogen;
	case EAstrosolDevStat::Temperature: return CoreTempC;
	case EAstrosolDevStat::Radiation: return RadiationDose;
	default: return 0.0f;
	}
}

void UAstrosolSurvivalComponent::RestoreSave(
	float InHealth,
	float InHunger,
	float InThirst,
	float InOxygen,
	float InSuitEnergy,
	float InSuitIntegrity,
	float InHydrogen,
	float InCoreTempC,
	float InRadiation)
{
	DevSetStat(EAstrosolDevStat::Health, InHealth);
	DevSetStat(EAstrosolDevStat::Hunger, InHunger);
	DevSetStat(EAstrosolDevStat::Thirst, InThirst);
	DevSetStat(EAstrosolDevStat::Oxygen, InOxygen);
	DevSetStat(EAstrosolDevStat::SuitEnergy, InSuitEnergy);
	DevSetStat(EAstrosolDevStat::SuitIntegrity, InSuitIntegrity);
	DevSetStat(EAstrosolDevStat::Hydrogen, InHydrogen);
	DevSetStat(EAstrosolDevStat::Temperature, InCoreTempC);
	DevSetStat(EAstrosolDevStat::Radiation, InRadiation);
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
	case EAstrosolDevStat::Hydrogen:
		Hydrogen = FMath::Clamp(Value, 0.0f, 100.0f);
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
		DevSetStat(Stat, AstrosolSurvival::CoreNeutralC());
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
	case EAstrosolDevStat::Hydrogen:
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

FAstrosolShelterSample UAstrosolSurvivalComponent::GetShelterSample() const
{
	return Shelter ? Shelter->GetSample() : FAstrosolShelterSample();
}

float UAstrosolSurvivalComponent::TierDamage(bool bSafe, bool bLight, float LightDps, float HeavyDps)
{
	if (bSafe)
	{
		return 0.0f;
	}
	return bLight ? LightDps : HeavyDps;
}

void UAstrosolSurvivalComponent::SetPodLifeSupport(bool bOn, float CabinTempC)
{
	bPodLifeSupport = bOn;
	PodCabinTempC = CabinTempC;
	UpdateEnvironment();
}

void UAstrosolSurvivalComponent::StepSurvival()
{
	const float Dt = AstrosolSurvival::StepSeconds;
	UpdateEnvironment();
	if (bPodLifeSupport)
	{
		const AAstrosolCharacter* Rider = Cast<AAstrosolCharacter>(GetOwner());
		if (Rider && Rider->GetFlashlight())
		{
			Rider->GetFlashlight()->UpdatePower();
		}
		return;
	}

	float DrainMul = 1.0f;
	if (const AAstrosolCharacter* SprintCharacter = Cast<AAstrosolCharacter>(GetOwner()))
	{
		if (SprintCharacter->IsSprinting())
		{
			DrainMul = FMath::Max(AstrosolSurvival::SprintDrainMultiplier(), 1.0f);
		}
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Hunger))
	{
		Hunger = FMath::Max(0.0f, Hunger - AstrosolSurvival::HungerDrain() * DrainMul * Dt);
	}
	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Thirst))
	{
		Thirst = FMath::Max(0.0f, Thirst - AstrosolSurvival::ThirstDrain() * DrainMul * Dt);
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Oxygen))
	{
		const AAstrosolCharacter* RoomCharacter = Cast<AAstrosolCharacter>(GetOwner());
		UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this);
		const bool bRoomAir = Rooms && Rooms->PlayerBreathesRoomAir(RoomCharacter);
		if (!bRoomAir)
		{
			float OxygenRate = AstrosolSurvival::OxygenDrain() * DrainMul;
			if (SuitIntegrity < AstrosolSurvival::IntegrityLeakBelow)
			{
				OxygenRate *= 2.0f;
			}
			Oxygen = FMath::Max(0.0f, Oxygen - OxygenRate * Dt);
		}
	}

	UAstrosolFlashlightComponent* Flashlight = nullptr;
	if (const AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(GetOwner()))
	{
		Flashlight = Character->GetFlashlight();
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolSurvival flashlight"),
			TEXT("UAstrosolSurvivalComponent::StepSurvival"),
			TEXT("Survival owner is not an Astrosol character, so flashlight drain cannot run"));
	}

	const bool bLampOn = Flashlight && Flashlight->IsOn();
	if (bLampOn && !AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitEnergy))
	{
		SuitEnergy = FMath::Max(0.0f, SuitEnergy - AstrosolSurvival::FlashlightDrain() * Dt);
	}
	if (Flashlight)
	{
		Flashlight->UpdatePower();
	}

	if (const AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(GetOwner()))
	{
		if (UAstrosolSuitComponent* Suit = Character->GetSuit())
		{
			Suit->UpdateLeakLoopFromSurvival();
		}
	}

	if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Radiation))
	{
		// Between the two thresholds the dose holds steady.
		if (RadsPerSecond >= AstrosolSurvival::DoseGainFromRads())
		{
			RadiationDose += RadsPerSecond * AstrosolSurvival::DoseGain() * Dt;
		}
		else if (RadsPerSecond < AstrosolSurvival::DoseRecoverBelowRads())
		{
			RadiationDose -= AstrosolSurvival::DoseRecover() * Dt;
		}
		RadiationDose = FMath::Clamp(RadiationDose, 0.0f, 100.0f);
	}

	if (RadsPerSecond > 0.0f && !AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitIntegrity))
	{
		SuitIntegrity = FMath::Max(0.0f, SuitIntegrity - AstrosolSurvival::IntegrityLossRate() * Dt);
	}

	if (bClimateControl)
	{
		const float ClimateCost = GetClimateEnergyPerSecond() * Dt;
		if (!ConsumeSuitEnergy(ClimateCost)
			|| (SuitEnergy <= 0.0f && !AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::SuitEnergy)))
		{
			bClimateControl = false;
		}
		else if (!AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Temperature))
		{
			const float Neutral = AstrosolSurvival::CoreNeutralC();
			const float StepC = AstrosolSurvival::ClimateRecoverRate() * Dt;
			if (CoreTempC < Neutral)
			{
				CoreTempC = FMath::Min(Neutral, CoreTempC + StepC);
			}
			else if (CoreTempC > Neutral)
			{
				CoreTempC = FMath::Max(Neutral, CoreTempC - StepC);
			}
		}
	}

	if (!bClimateControl && !AstrosolDevFlags::StatIsPaused(EAstrosolDevStat::Temperature))
	{
		const float Gap = ExposureTempC - CoreTempC;
		float Follow = AstrosolSurvival::CoreFollowRate();
		const bool bTowardNeutral =
			(CoreTempC < AstrosolSurvival::CoreNeutralC() && Gap > 0.0f)
			|| (CoreTempC > AstrosolSurvival::CoreNeutralC() && Gap < 0.0f);
		if (bTowardNeutral)
		{
			Follow *= AstrosolSurvival::CoreRecoverMultiplier();
		}
		const float NextCore = CoreTempC + Gap * Follow * Dt;
		if (CoreTempC < AstrosolSurvival::CoreNeutralC() && NextCore >= AstrosolSurvival::CoreNeutralC())
		{
			CoreTempC = AstrosolSurvival::CoreNeutralC();
		}
		else if (CoreTempC > AstrosolSurvival::CoreNeutralC() && NextCore <= AstrosolSurvival::CoreNeutralC())
		{
			CoreTempC = AstrosolSurvival::CoreNeutralC();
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
		RadiationDose < AstrosolSurvival::DoseLightAt(),
		RadiationDose < AstrosolSurvival::DoseHeavyAt(),
		AstrosolSurvival::DoseLightDps(),
		AstrosolSurvival::DoseHeavyDps()) * Dt;
	Damage += TierDamage(
		CoreTempC >= AstrosolSurvival::CoreSafeMinC() && CoreTempC <= AstrosolSurvival::CoreSafeMaxC(),
		CoreTempC >= AstrosolSurvival::CoreHeavyMinC() && CoreTempC <= AstrosolSurvival::CoreHeavyMaxC(),
		AstrosolSurvival::ThermalLightDps(),
		AstrosolSurvival::ThermalHeavyDps()) * Dt;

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

	if (bPodLifeSupport)
	{
		if (Shelter)
		{
			Shelter->UpdateFromSurvivalTimer();
		}
		ExposureTempC = PodCabinTempC;
		CoreTempC = AstrosolSurvival::CoreNeutralC();
		RadsPerSecond = 0.0f;
		return;
	}

	if (Shelter)
	{
		Shelter->UpdateFromSurvivalTimer();
	}

	const float SunFactor = SunElevationFactor();
	const float GiantFactor = GiantLampFactor();
	const FAstrosolShelterSample Sample = Shelter ? Shelter->GetSample() : FAstrosolShelterSample();
	const float SunGain = FMath::Clamp(Sample.SunVisibility, 0.0f, 1.0f) * SunFactor;
	const float GiantGain = FMath::Clamp(Sample.GiantVisibility, 0.0f, 1.0f) * GiantFactor;
	const float SurfaceC = FMath::Lerp(AstrosolSurvival::NightExposureC(), AstrosolSurvival::DayExposureC(), SunGain)
		+ AstrosolSurvival::GiantWarmthC() * GiantGain;
	ExposureTempC = FMath::Lerp(SurfaceC, Sample.UndergroundC, FMath::Clamp(Sample.Shelter, 0.0f, 1.0f));
	RadsPerSecond = AstrosolSurvival::SunRads() * SunGain + AstrosolSurvival::GiantRads() * GiantGain;
}

void UAstrosolSurvivalComponent::GetOutsideConditions(float& OutTempC, float& OutRads) const
{
	// The pod's hull would shade this reading, so it measures open sky.
	const float SunGain = SunElevationFactor();
	const float GiantGain = GiantLampFactor();
	OutTempC = FMath::Lerp(AstrosolSurvival::NightExposureC(), AstrosolSurvival::DayExposureC(), SunGain) + AstrosolSurvival::GiantWarmthC() * GiantGain;
	OutRads = AstrosolSurvival::SunRads() * SunGain + AstrosolSurvival::GiantRads() * GiantGain;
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
		return It->GetSunLampFraction();
	}

	AstrosolLogFailure(
		TEXT("AstrosolSurvival sun"),
		TEXT("UAstrosolSurvivalComponent::SunElevationFactor"),
		TEXT("No sky rig was found for sun elevation"));
	return 0.0f;
}

float UAstrosolSurvivalComponent::GiantLampFactor() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSurvival giant"),
			TEXT("UAstrosolSurvivalComponent::GiantLampFactor"),
			TEXT("Survival component has no world"));
		return 0.0f;
	}

	for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
	{
		return It->GetGiantLampFraction();
	}

	AstrosolLogFailure(
		TEXT("AstrosolSurvival giant"),
		TEXT("UAstrosolSurvivalComponent::GiantLampFactor"),
		TEXT("No sky rig was found for the giant lamp fraction"));
	return 0.0f;
}
