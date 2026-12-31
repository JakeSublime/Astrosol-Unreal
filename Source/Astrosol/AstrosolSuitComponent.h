#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"
#include "AstrosolSuitAnimInstance.h"
#include "Components/ActorComponent.h"
#include "AstrosolSuitComponent.generated.h"

class AAstrosolCharacter;
class AAstrosolSkyRig;
class UAnimSequence;
class UAstrosolHeldItems;
class UAstrosolWristDisplay;
class UBlendSpace;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * The worn suit: movement, falls, arms, sunshade, wrist display, and cracks.
 * The pose and camera update on the frame so they match look this frame.
 * Wrist numbers refresh on the HUD timer and the gas-leak loop on the survival timer.
 */
UCLASS(ClassGroup = (Astrosol), meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolSuitComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolSuitComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	bool IsReady() const { return bReady; }
	/** True during any fall clip, while the camera follows the clip and controls are locked. */
	bool IsFallDamagePlaying() const { return bFalling; }
	bool IsVisorBusy() const { return bVisorBusy || bVisorQueued; }
	/** 1 when the sunshade is cutting glare, 0 when the visor is open. */
	float GetSunshadeCut() const;
	USkeletalMeshComponent* GetBodyMesh() const { return BodyMesh; }
	bool GetSocketTransform(FName SocketName, FTransform& OutTransform) const;
	USkeletalMeshComponent* FindSocketMesh(FName SocketName) const { return BodyMesh; }
	/** False while the hands are busy falling or holding a consumable. */
	bool CanHoldConverter() const;

	/** While riding the drop pod the arms and legs are hidden and the suit holds still. */
	void SetRidingDropPod(bool bRiding);
	void SetRideShake(const FRotator& Shake) { RideShake = Shake; }
	/** Camera offset from the actor origin in actor space. */
	FVector GetEyeOffset() const;

	/** Hides the helmet, visor, and shade from the camera for screenshots. */
	void SetHelmetHidden(bool bHidden);
	bool IsHelmetHidden() const { return bHelmetHidden; }

	void NotifyJump();
	/** FallDamage of 0 or less is a normal landing. */
	void NotifyLand(float FallDamage);
	/** Starts the tumble out of the drop pod. SecondsToGround is how long until the hands should touch. */
	void StartPodFall(float SecondsToGround = 0.45f);
	void TryToggleVisor();
	void SetWristHeld(bool bHeld);
	void ClickWrist();
	void StepWristPage(int32 Step);
	bool IsWristRaised() const { return WristDisplay && bWristHeld && (Wrist == EWrist::Raising || Wrist == EWrist::Up); }
	bool ProjectWristScreen(class APlayerController* PC, FVector2D& OutViewport) const;
	void RefreshWrist();
	void UpdateLeakLoopFromSurvival();
	void SnapHelmetLag();
	void ApplyConverterArmAim(float DeltaTime, const FVector& AimPoint, bool bAimValid);
	/** Where the converter's beam starts, in the space of ToolSocket_R. */
	void SetConverterMuzzle(const FVector& MuzzleInSocket) { Pose.AimMuzzle = MuzzleInSocket; }

private:
	enum class EClip : uint8
	{
		Jump, Float, Land, FallLight, FallHeavy, PodFall,
		HoldTool, HoldItem,
		WristRaise, WristHold, WristLower,
		VisorDown, VisorUp,
		Count
	};
	enum class EWrist : uint8 { Down, Raising, Up, Lowering };

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> BodyMesh;
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> Followers;
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> Limbs;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> CrackLightMesh;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> CrackHeavyMesh;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> LeakMesh;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> VisorGlassMaterial;
	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> Clips;
	UPROPERTY()
	TObjectPtr<UBlendSpace> Locomotion;
	UPROPERTY()
	TObjectPtr<UBlendSpace> WristLocomotion;
	UPROPERTY()
	TObjectPtr<UAnimSequence> SprintClip;
	UPROPERTY()
	TObjectPtr<UAnimSequence> WristSprintClip;
	UPROPERTY()
	TObjectPtr<UAstrosolWristDisplay> WristDisplay;
	UPROPERTY()
	TObjectPtr<UAstrosolHeldItems> HeldItems;

	FAstrosolSuitPoseState Pose;
	TWeakObjectPtr<AAstrosolSkyRig> Sky;

	bool bReady = false;
	bool bHelmetHidden = false;
	bool bRidingDropPod = false;
	FRotator RideShake = FRotator::ZeroRotator;

	EClip BodyClip = EClip::Count;
	bool bBodyLoops = false;
	bool bPreviousLoops = false;
	float BlendSeconds = 0.15f;
	float BlendAlpha = 1.0f;
	float JogRate = 1.3f;
	float FullStrideSpeed = 400.0f;
	float StrideSeconds = 0.7f;
	float SprintWeight = 0.0f;
	float JogFootL = 0.0f;
	float JogFootR = 0.5f;
	float SprintFootL = 0.0f;
	float SprintFootR = 0.5f;
	float StepLiftCm = 8.0f;
	float SprintStepLiftCm = 12.0f;
	float StepLiftWeight = 0.0f;
	float StepLiftNow = 0.0f;
	float AirSeconds = 0.0f;

	bool bFalling = false;
	float FallRate = 1.0f;
	float FallSeconds = 0.0f;
	/** Span of pod_fall, in seconds, when the wrist screen is lit. */
	float PodScreenOn = -1.0f;
	float PodScreenOff = -1.0f;
	float HeavyFallDamage = 20.0f;

	EAstrosolItemId HeldItem = EAstrosolItemId::None;
	EAstrosolItemId WantedItem = EAstrosolItemId::None;
	float HoldAlpha = 0.0f;
	float AimDistance = 200.0f;
	bool bAimValid = false;

	EWrist Wrist = EWrist::Down;
	bool bWristHeld = false;
	float WristTime = 0.0f;

	bool bVisorDown = false;
	bool bVisorBusy = false;
	bool bVisorQueued = false;
	float VisorTime = 0.0f;
	float SunshadeDownAt = 0.5f;
	float SunshadeUpAt = 0.5f;

	int32 CrackLevel = -1;
	float HelmetYaw = 0.0f;
	float HelmetPitch = 0.0f;
	bool bLoggedMissingSky = false;
	bool bLoggedMissingAnim = false;
	bool bLoggedMissingFootBone = false;

	AAstrosolCharacter* Character() const;
	UAstrosolSuitAnimInstance* Anim();
	UAnimSequence* Clip(EClip Which) const;
	float Length(EClip Which) const;

	void LoadSuit();
	USkeletalMeshComponent* AddMesh(const TCHAR* Name, bool bLeader = false);
	void AddLeak();
	void SetLimbsHidden(bool bHidden);

	void PlayBody(EClip Which, bool bLoop, float Blend);
	void StartFall(EClip Which);
	void EndFall();
	void UpdateBody(float DeltaTime);
	void UpdateStride(float DeltaTime);
	void UpdateHold(float DeltaTime);
	void UpdateWrist(float DeltaTime);
	void UpdateVisor(float DeltaTime);
	void StartVisor();
	void FinishVisor();
	void UpdateIntegrityView();
	void UpdateLook(float DeltaTime);
	void ApplyPose();
	void FollowCamera();
	void UpdateVisorSunGlint();
	void ApplyHelmetVisibility();
	bool FootLocation(bool bLeft, FVector& OutLocation) const;
	void PlaceFootprints(bool bLeft, bool bRight, bool bBoth);
	float LivePitch() const;
};
