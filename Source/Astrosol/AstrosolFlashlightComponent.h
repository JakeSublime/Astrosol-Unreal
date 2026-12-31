#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolFlashlightComponent.generated.h"

class UPointLightComponent;
class USpotLightComponent;

/**
 * Helmet flashlight on the upper right of the helmet, outside the shell.
 * Starts off. F toggles it. The suit remounts the lamp each frame so it
 * follows the helmet. Drain lives on the 0.25 s survival timer
 * and reads helmet_energy_drain from Config/player.cfg.
 * A faint red interior helmet light stays on and does not drain energy.
 */
UCLASS(ClassGroup = (Astrosol), meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolFlashlightComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolFlashlightComponent();

	virtual void BeginPlay() override;

	/** True while the lamp is lit. */
	bool IsOn() const { return bLampOn; }
	/** True while the switch is on, even when the suit has no power for the lamp. */
	bool IsSwitchedOn() const { return bSwitchedOn; }
	void Toggle();
	/** Silently lights or darkens a switched-on lamp as suit power comes and goes. */
	void UpdatePower();
	void AttachToHelmet();

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpotLightComponent> Lamp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPointLightComponent> InteriorLamp;

	bool bLampOn = false;
	bool bSwitchedOn = false;
	bool bMountedOnHelmet = false;

	void EnsureLamp();
	void EnsureInteriorLamp();
	void ConfigureLamp();
	void ConfigureInteriorLamp();
	void AttachLampToCamera();
	void ApplyLampState();
	void PlayFlashlightCue();
	bool CanTurnOn() const;
};
