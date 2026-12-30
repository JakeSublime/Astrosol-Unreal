#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "AstrosolSuitAnimInstance.generated.h"

class UAnimSequence;
class UBlendSpace;

/** One body pose: a clip, or the locomotion blend space when Clip is null. */
struct FAstrosolSuitBodyPose
{
	const UAnimSequence* Clip = nullptr;
	float Time = 0.0f;
};

/** Everything the suit component decides for one pose. */
struct FAstrosolSuitPoseState
{
	const UBlendSpace* Locomotion = nullptr;
	const UBlendSpace* WristLocomotion = nullptr;
	const UAnimSequence* Sprint = nullptr;
	const UAnimSequence* WristSprint = nullptr;
	/** X is right speed and Y is forward speed, in blend space units. */
	FVector2D Move = FVector2D::ZeroVector;
	/** Position in the stride, 0 to 1. Shared by every jog clip. */
	float StridePhase = 0.0f;
	/** 1 replaces the forward jog with the sprint clip. */
	float SprintWeight = 0.0f;
	float IdleTime = 0.0f;
	float WristHoldTime = 0.0f;

	FAstrosolSuitBodyPose Body;
	FAstrosolSuitBodyPose PreviousBody;
	/** 1 shows only Body. */
	float BodyBlend = 1.0f;

	const UAnimSequence* HoldClip = nullptr;
	float HoldWeight = 0.0f;
	/** Aim target in mesh space. */
	FVector AimTarget = FVector::ZeroVector;
	/** Where the converter's beam starts, in the space of ToolSocket_R. */
	FVector AimMuzzle = FVector(14.1, 0.0, 5.8);
	float AimWeight = 0.0f;

	const UAnimSequence* WristClip = nullptr;
	float WristTime = 0.0f;
	float WristWeight = 0.0f;
	/** 1 takes the left arm from the wrist blend space while on the ground. */
	float WristMoveWeight = 0.0f;

	const UAnimSequence* VisorClip = nullptr;
	float VisorTime = 0.0f;
	float VisorWeight = 0.0f;

	/** Look relative to the body, in degrees. */
	float LookPitch = 0.0f;
	float HelmetPitch = 0.0f;
	float HelmetYaw = 0.0f;
	/** 1 turns the helmet with look. 0 leaves it on the clip. */
	float LookWeight = 1.0f;
};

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

private:
	FAstrosolSuitPoseState State;
	FName ToolBone = NAME_None;
	FTransform ToolLocal = FTransform::Identity;
	bool bLoggedMissingBones = false;
	bool bLoggedEmptyBlend = false;

	void SampleBody(const FAstrosolSuitBodyPose& Body, FPoseContext& Output);
	void SampleBlendSpace(const UBlendSpace* Space, float CenterTime, const UAnimSequence* SprintClip, FPoseContext& Output);
};

/** Builds the suit pose from the state the suit component sets each frame. */
UCLASS()
class ASTROSOL_API UAstrosolSuitAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	FAstrosolSuitPoseState State;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
