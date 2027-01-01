#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolDevFlags.h"
#include "AstrosolShelter.h"
#include "AstrosolSurvivalComponent.generated.h"

/**
 * Suit vitals. Drain and exposure advance on a short timer, not on the frame.
 */
UCLASS(ClassGroup = (Astrosol), meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolSurvivalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolSurvivalComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	float GetHealth() const { return Health; }
	float GetHunger() const { return Hunger; }
	float GetThirst() const { return Thirst; }
	float GetOxygen() const { return Oxygen; }
	float GetSuitEnergy() const { return SuitEnergy; }
	float GetSuitIntegrity() const { return SuitIntegrity; }
	float GetCoreTempC() const { return CoreTempC; }
	float GetExposureTempC() const { return ExposureTempC; }
	float GetRadiationDose() const { return RadiationDose; }
	float GetRadsPerSecond() const { return RadsPerSecond; }
	float GetElevationMeters() const { return ElevationMeters; }
	/** Latest shade and cover sample used by survival. */
	FAstrosolShelterSample GetShelterSample() const;
	/** Hydrogen tank fill, 0 to 100. */
	float GetHydrogen() const { return Hydrogen; }
	/** Seconds of burn a full tank holds. Set by the jump jet from the worn suit. */
	void SetHydrogenCapacitySeconds(float Seconds);
	/** Takes up to Seconds of burn from the tank and returns how much was available. */
	float DrawHydrogenSeconds(float Seconds);

	/** While sprinting, hunger, thirst, and oxygen drain faster. */
	void SetSprinting(bool bInSprinting) { bSprinting = bInSprinting; }

	bool IsClimateControlOn() const { return bClimateControl; }
	/** Turning it on fails when suit energy is empty. */
	void SetClimateControl(bool bOn);
	/** Suit energy per second climate control costs right now, whether on or off. */
	float GetClimateEnergyPerSecond() const;

	/** While hooked up to the drop pod nothing drains, there is no radiation, and core temperature is neutral. */
	void SetPodLifeSupport(bool bOn, float CabinTempC = 21.0f);
	/** Open-sky conditions outside the drop pod, which its cabin hides from the suit. */
	void GetOutsideConditions(float& OutTempC, float& OutRads) const;

	bool ConsumeSuitEnergy(float Amount);
	/** Hits that are not hunger, thirst, oxygen, heat, cold, or radiation. Plays damage.ogg. */
	void ApplyHitDamage(float Amount);
	/** Landing faster than 9 m/s deals 4 health per extra m/s and wears the suit at 5% of that damage. */
	void ApplyFallDamage(float DownwardSpeedCms);
	void RestoreHealth(float Amount);
	void RestoreHunger(float Amount);
	void RestoreThirst(float Amount);
	void RestoreOxygen(float Amount);
	void RestoreSuitEnergy(float Amount);
	void RestoreSuitIntegrity(float Amount);
	void RestoreHydrogen(float Amount);
	/** Sets the saved vitals. Values are clamped the same way the cheat menu clamps them. */
	void RestoreSave(
		float InHealth,
		float InHunger,
		float InThirst,
		float InOxygen,
		float InSuitEnergy,
		float InSuitIntegrity,
		float InHydrogen,
		float InCoreTempC,
		float InRadiation);

	float GetDevStat(EAstrosolDevStat Stat) const;
	void DevSetStat(EAstrosolDevStat Stat, float Value);
	void DevRefillStat(EAstrosolDevStat Stat);
	void DevEmptyStat(EAstrosolDevStat Stat);
	void DevRefillAll();
	void DevEmptyAll();

private:
	UPROPERTY()
	float Health = 100.0f;

	UPROPERTY()
	float Hunger = 80.0f;

	UPROPERTY()
	float Thirst = 70.0f;

	UPROPERTY()
	float Oxygen = 100.0f;

	UPROPERTY()
	float SuitEnergy = 100.0f;

	UPROPERTY()
	float SuitIntegrity = 50.0f;

	UPROPERTY()
	float CoreTempC = 37.0f;

	UPROPERTY()
	float ExposureTempC = -160.0f;

	UPROPERTY()
	float RadiationDose = 0.0f;

	UPROPERTY()
	float RadsPerSecond = 0.0f;

	UPROPERTY()
	float ElevationMeters = 0.0f;

	float Hydrogen = 100.0f;
	float HydrogenCapacitySeconds = 60.0f;
	bool bSprinting = false;
	bool bClimateControl = false;

	FTimerHandle SurvivalTimer;
	bool bPodLifeSupport = false;
	float PodCabinTempC = 21.0f;

	void StepSurvival();
	void UpdateEnvironment();
	float SunElevationFactor() const;
	float GiantLampFactor() const;
	static float TierDamage(bool bSafe, bool bLight, float LightDps, float HeavyDps);

	TUniquePtr<FAstrosolShelter> Shelter;
};
