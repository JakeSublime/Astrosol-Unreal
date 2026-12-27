#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "AstrosolSuitAnimInstance.generated.h"

class UAnimSequence;

/**
 * Plays one suit clip, overlays hold and visor bones, nods the lagged helmet,
 * then aims Shoulder_R and UpperArm_R at the crosshair. The suit component owns
 * clip choice, visor time, helmet lag, and the live converter aim point.
 */
USTRUCT()
struct FAstrosolSuitAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FAstrosolSuitAnimProxy() = default;
	explicit FAstrosolSuitAnimProxy(UAnimInstance* InAnimInstance)
		: FAnimInstanceProxy(InAnimInstance)
	{
	}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	UAnimSequence* BodySequence = nullptr;
	UAnimSequence* HoldSequence = nullptr;
	UAnimSequence* VisorSequence = nullptr;
	float BodyTime = 0.0f;
	float VisorTime = 0.0f;
	bool bHoldTool = false;
	bool bVisorOverlay = false;
	bool bVisorBusy = false;
	bool bFallDamagePlaying = false;
	float HelmetYawLagDeg = 0.0f;
	float HelmetPitchDeg = 0.0f;
	bool bConverterArmAim = false;
	bool bResetConverterAim = false;
	FVector ConverterAimPoint = FVector::ZeroVector;
	FVector ConverterMuzzleLocal = FVector::ZeroVector;
	float ConverterAimDelta = 0.0f;
	FTransform MeshWorld = FTransform::Identity;
	FVector AimYawUp = FVector::UpVector;
	FVector AimBodyForward = FVector::ForwardVector;
	FVector AimLookForward = FVector::ForwardVector;
	FName ToolSocketBone = NAME_None;
	FTransform ToolSocketLocal = FTransform::Identity;
	bool bHaveToolSocket = false;
	float ShoulderAimYaw = 0.0f;
	float ShoulderAimPitch = 0.0f;
	float UpperAimYaw = 0.0f;
	float UpperAimPitch = 0.0f;
	bool bConverterAimLive = false;
	bool bLoggedMissingNeck = false;
	bool bLoggedMissingHead = false;
	bool bLoggedMissingHoldRest = false;
	bool bLoggedDegeneratePitchAxis = false;
	bool bLoggedMissingAimBones = false;
	bool bLoggedMissingAimSocket = false;
	bool bLoggedAimForward = false;
	bool bLoggedAimAxis = false;
	bool bLoggedAimYawHoriz = false;
	bool bLoggedAimYawFlip = false;
	bool bLoggedAimYawJump = false;
	bool bLoggedAimRightSide = false;
	bool bLoggedAimPitchAxis = false;
	bool bLoggedAimHoldUp = false;
	bool bLoggedAimBoneBasis = false;
};

UCLASS()
class ASTROSOL_API UAstrosolSuitAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	void SetBodyClip(UAnimSequence* Sequence, float Time, bool bLooping);
	void SetHoldTool(bool bHold, UAnimSequence* HoldSequence);
	void SetVisorOverlay(UAnimSequence* Sequence, float Time, bool bActive, bool bBusy);
	void SetHelmetLook(float YawLagDeg, float PitchDeg, bool bFallDamagePlaying);
	void SetConverterArmAim(bool bAim, const FVector& AimPoint, const FVector& MuzzleLocal, float DeltaTime);
	void ResetConverterArmAim();

	UAnimSequence* BodySequence = nullptr;
	UAnimSequence* HoldSequence = nullptr;
	UAnimSequence* VisorSequence = nullptr;
	float BodyTime = 0.0f;
	float VisorTime = 0.0f;
	bool bBodyLooping = true;
	bool bHoldTool = false;
	bool bVisorOverlay = false;
	bool bVisorBusy = false;
	bool bFallDamagePlaying = false;
	float HelmetYawLagDeg = 0.0f;
	float HelmetPitchDeg = 0.0f;
	bool bConverterArmAim = false;
	bool bResetConverterAim = false;
	FVector ConverterAimPoint = FVector::ZeroVector;
	FVector ConverterMuzzleLocal = FVector::ZeroVector;
	float ConverterAimDelta = 0.0f;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
