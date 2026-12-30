#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolJumpJetComponent.generated.h"

class AAstrosolCharacter;

/**
 * The suit's jump jet. Firing spends a short stamina bar, and refilling that bar
 * draws on the hydrogen tank in the survival component.
 * It ticks only while the player is airborne with the jet on or the gauge is changing.
 * Otherwise a short timer refills the stamina.
 */
UCLASS(ClassGroup = (Astrosol), meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolJumpJetComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolJumpJetComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void Toggle();
	bool IsOn() const { return bOn; }
	bool IsFiring() const { return bFiring; }
	/** Stamina left, 0 to 1. */
	float GetStamina() const { return Stamina; }
	/** True after the stamina ran empty, until enough has refilled. */
	bool IsLockedOut() const { return bLockedOut; }

	/** Jump key went down. bAirborne is whether the player was already in the air. */
	void JumpPressed(bool bAirborne);
	void JumpReleased();
	/** Call when the player leaves or reaches the ground. */
	void NotifyAirborne(bool bAirborne);

private:
	bool bOn = false;
	bool bFiring = false;
	bool bLockedOut = false;
	bool bAirborne = false;
	bool bJumpHeld = false;
	bool bNeedNewPress = false;
	bool bWaitForApex = false;
	bool bHasJet = false;
	bool bSteering = false;
	float Stamina = 1.0f;
	float JetBurnSeconds = 0.0f;
	float JetThrust = 0.0f;
	float JetMaxClimbSpeed = 0.0f;
	float HydrogenTankSeconds = 0.0f;
	float SteerAirControl = 0.35f;
	float RechargeRate = 0.25f;
	float UnlockShare = 0.5f;
	float JetAirControl = 0.6f;
	float ShownStamina = -1.0f;
	float ShownHydrogen = -1.0f;
	bool bShownLocked = false;
	bool bShownGauge = false;
	FTimerHandle IdleTimer;

	AAstrosolCharacter* GetAstrosolCharacter() const;
	void ReadConfig();
	void ResolveSuit();
	bool HasJet() const { return bHasJet && JetBurnSeconds > 0.0f; }
	bool CanFireNow() const;
	void TryStartFiring();
	void StartFiring();
	void StopFiring();
	void ApplyThrust(float DeltaTime);
	void UpdateSteering();
	/** 0 silent, 1 firing, 2 steering. */
	void SetJetSound(uint8 Mode);
	uint8 JetSoundMode = 0;
	void DrainStamina(float DeltaTime);
	void RechargeStamina(float DeltaTime);
	void RefreshLockout();
	void UpdateActivity();
	void PushGauge();
	void StepIdle();
	bool GaugeVisible() const;
	bool StaminaChanging() const;
};
