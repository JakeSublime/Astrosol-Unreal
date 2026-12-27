#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolDevFlags.h"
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

	FTimerHandle SurvivalTimer;

	void StepSurvival();
	void UpdateEnvironment();
	float SunElevationFactor() const;
	float GiantLampFactor() const;
	static float TierDamage(bool bSafe, bool bLight, float LightDps, float HeavyDps);
};
