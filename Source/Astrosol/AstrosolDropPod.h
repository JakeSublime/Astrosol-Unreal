#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolDropPod.generated.h"

class AAstrosolCharacter;
class AVoxelWorld;
class UAstrosolContainerComponent;
class UAstrosolMoonInvokerComponent;
class UAstrosolWristDisplay;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Moments in the drop pod opening where a sound can play. */
enum class EAstrosolDropPodCue : uint8
{
	AlarmStart,
	AlarmStop,
	RattleStart,
	RattleStop,
	ThrustersStart,
	ThrustersEase,
	ThrustersStop,
	Touchdown,
	HatchBlast,
	Fall
};

/**
 * The drop pod that opens a new game. It falls, lands, waits for the player to eject,
 * blows its hatch off, and carries the player outside. Afterward it stays in the world.
 * It ticks only until the player is back on their feet.
 */
UCLASS()
class ASTROSOL_API AAstrosolDropPod : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolDropPod();

	static bool IsEnabled();
	static float CabinTempC();
	/** Spawns the pod above the landing spot in the world layout. Null when that fails. */
	static AAstrosolDropPod* SpawnForLanding(AVoxelWorld* VoxelWorld);

	void BeginRide(AAstrosolCharacter* InRider);
	/** Blows the hatch off when the pod has landed and the rider is looking at the eject button. */
	void TryEject();
	UAstrosolContainerComponent* GetLocker() const { return Locker; }
	/** True when the locker is usable and the player is looking at it from within reach. */
	bool IsLookingAtLocker() const;
	/** Ground just outside the hatch. */
	FVector GetExitGround() const { return Landing.TransformPosition(ExitGround); }
	/** Updates the locker prompt. Called on a short timer. */
	void UpdateLockerPrompt();

	/** For the automated capture: starts the fall or blows the hatch. */
	void CaptureSkipTo(bool bBlowHatch);
	FVector CaptureScreenPoint(int32 Index) const;
	/** Lands the pod at once and leaves the rider seated. */
	void SkipToLanded();
	uint8 GetPhaseId() const { return static_cast<uint8>(Phase); }
	bool HasLeftSeat() const;
	/** Puts a loaded run back in the seat, or outside with the hatch gone. */
	void RestoreLoadedRide(bool bPlayerOutside, bool bHatchGone);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class EPhase : uint8
	{
		Idle,
		Holding,
		Falling,
		Braking,
		Settling,
		Seated,
		HatchOpen,
		Exiting,
		GettingUp,
		Done
	};

	struct FSettings
	{
		float SinkCm = 8.0f;
		float StartHeightCm = 50000.0f;
		float FadeInSeconds = 0.6f;
		float HoldSeconds = 4.0f;
		float FallSpeedCm = 2800.0f;
		float FallRampSeconds = 2.5f;
		float BrakeHeightCm = 7000.0f;
		float SettleHeightCm = 400.0f;
		float SettleSpeedCm = 150.0f;
		float EjectDelaySeconds = 1.0f;
		float EjectAimCm = 20.0f;
		float LookArcDeg = 160.0f;
		float ExitDelaySeconds = 1.0f;
		float ExitSeconds = 1.2f;
		float RumbleDeg = 0.25f;
		float ThrustShakeDeg = 0.7f;
		float SettleShake = 0.25f;
		float BumpCm = 1.0f;
		int32 StreakCount = 700;
		int32 WispCount = 60;
		float DustSpeedCm = 2200.0f;
		float StreakWidthCm = 1.6f;
		float StreakLengthCm = 70.0f;
		float WispSizeCm = 140.0f;
		float DustOpacity = 0.85f;
		float DustBrightness = 0.8f;
		float LightCd = 10.0f;
		FLinearColor LightColor = FLinearColor::White;
		float AlarmCd = 25.0f;
		FLinearColor AlarmColor = FLinearColor::Red;
		float AlarmPeriodSeconds = 2.0f;
		FVector HatchVelocityCm = FVector::ZeroVector;
		float HatchSpinDeg = 160.0f;
		float SmokeFadeSeconds = 30.0f;
		float SettleSound = 0.6f;
	};

	/** The descent worked out from the settings. Speeds in cm/s, heights in cm. */
	struct FDescent
	{
		float FallSpeed = 0.0f;
		float RampSeconds = 0.0f;
		float FallSeconds = 0.0f;
		float BrakeHeight = 0.0f;
		float BrakeSeconds = 0.0f;
		float SettleHeight = 0.0f;
		float SettleSpeed = 0.0f;
		float SettleSeconds = 0.0f;
	};

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Hatch;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Smoke;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Streaks;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> CabinLight;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> AlarmLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SmokeMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StreakMaterial;

	UPROPERTY()
	TObjectPtr<UAstrosolMoonInvokerComponent> GroundInvoker;

	UPROPERTY()
	TObjectPtr<UAstrosolContainerComponent> Locker;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> ScreenMesh;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolWristDisplay>> Screens;

	float ScreenRefreshSeconds = 0.0f;
	void BuildScreens();
	void UpdateScreens(float DeltaSeconds);
	void RefreshScreens();
	void TurnOffScreens();

	TWeakObjectPtr<AAstrosolCharacter> Rider;
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	FSettings Settings;
	FDescent Descent;
	EPhase Phase = EPhase::Idle;
	float PhaseSeconds = 0.0f;
	float RideSeconds = 0.0f;
	float KickSeconds = 100.0f;
	float KickStrength = 0.0f;
	float KickBumpCm = 0.0f;
	float DustTravelCm = 0.0f;
	float SmokeSeconds = 0.0f;
	float HatchSeconds = 0.0f;
	float AlarmFade = 1.0f;
	bool bPromptShown = false;
	FString PromptText;
	FTransform Landing;
	FVector SeatEye = FVector::ZeroVector;
	FVector DoorEye = FVector::ZeroVector;
	FVector ExitEye = FVector::ZeroVector;
	FVector ExitGround = FVector::ZeroVector;
	FVector EyeOffset = FVector(0.0, 0.0, 64.0);
	FQuat ExitLookStart = FQuat::Identity;
	FTimerHandle SmokeTimer;
	FTimerHandle HatchTimer;
	FTimerHandle LockerTimer;
	FTransform LockerFrame;
	float LockerReachCm = 300.0f;
	float LockerAimMarginCm = 6.0f;
	float LockerCheckSeconds = 0.1f;
	bool bLockerFromSeat = true;
	bool bLockerPromptShown = false;
	FString LockerPromptText;
	void SetupLocker();
	void ShowLockerPrompt(bool bShow);

	void ReadSettings();
	void PlanDescent();
	void SetHeight(float HeightCm);
	void StartThrusters();
	bool Assemble(AVoxelWorld* InWorld, const FTransform& InLanding);
	FVector SocketOr(FName Socket, const FVector& Fallback) const;
	void BuildStreaks();
	void HoldGroundCollision();
	void ReleaseGroundCollision();

	void EnterPhase(EPhase Next);
	void UpdateDust(float DeltaSeconds, float Amount);
	void UpdateAlarm(float DeltaSeconds);
	void UpdateShake(float Strength);
	void Kick(float Strength, float BumpCm);
	void PlaceRiderEye(const FVector& LocalEye);
	bool IsLookingAtEject() const;
	void ShowPrompt(bool bShow);
	void BlowHatch();
	void BeginExit();
	void UpdateExit();
	void FinishExit();
	void FinishRide();

	void SetSmoke(float Opacity);
	void TickSmokeFade();
	void WatchHatch();
	void RestHatch();
	bool TraceGround(const FVector& Near, double& OutZ) const;

	/** Every sound moment of the opening passes through here. */
	void PlayCue(EAstrosolDropPodCue Cue);
};
