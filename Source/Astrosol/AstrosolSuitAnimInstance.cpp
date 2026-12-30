#include "AstrosolSuitAnimInstance.h"

#include "Astrosol.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/BlendSpace.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"

namespace AstrosolSuitAnim
{
	// The mesh faces +Y. The helmet and camera bones look along their own +X.
	constexpr float MeshForwardYaw = 90.0f;
	constexpr float MaxAimDeg = 30.0f;

	FQuat LookRotation(float Pitch, float Yaw)
	{
		return FRotator(Pitch, MeshForwardYaw + Yaw, 0.0f).Quaternion();
	}

	void SampleClip(const UAnimSequence* Clip, float Time, FPoseContext& Output)
	{
		if (!Clip)
		{
			Output.ResetToRefPose();
			return;
		}
		FAnimationPoseData PoseData(Output);
		const float Clamped = FMath::Clamp(Time, 0.0f, Clip->GetPlayLength());
		Clip->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(Clamped), false));
	}

	void BlendBone(FTransform& Bone, const FTransform& Target, float Weight)
	{
		if (Weight >= 1.0f)
		{
			Bone = Target;
		}
		else if (Weight > 0.0f)
		{
			Bone.BlendWith(Target, Weight);
		}
	}

	void BlendPose(FCompactPose& Pose, const FCompactPose& Target, float Weight)
	{
		for (const FCompactPoseBoneIndex Bone : Pose.ForEachBoneIndex())
		{
			BlendBone(Pose[Bone], Target[Bone], Weight);
		}
	}

	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, FName Name)
	{
		const int32 MeshIndex = Bones.GetReferenceSkeleton().FindBoneIndex(Name);
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}

	FTransform MeshSpace(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform Result = FTransform::Identity;
		for (; Bone.IsValid(); Bone = Pose.GetParentBoneIndex(Bone))
		{
			Result = Result * Pose[Bone];
		}
		return Result;
	}

	void SetMeshSpace(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FTransform& Target)
	{
		FTransform Local = Target.GetRelativeTransform(MeshSpace(Pose, Pose.GetParentBoneIndex(Bone)));
		Local.NormalizeRotation();
		Pose[Bone] = Local;
	}

	bool IsForwardJogSample(const FBlendSample& Source)
	{
		return Source.SampleValue.Y > KINDA_SMALL_NUMBER && FMath::Abs(Source.SampleValue.X) <= KINDA_SMALL_NUMBER;
	}

	void SampleForwardWithSprint(const UAnimSequence* Jog, const UAnimSequence* Sprint, float SprintWeight, float StridePhase, FPoseContext& Output)
	{
		if (Sprint && SprintWeight >= 1.0f)
		{
			SampleClip(Sprint, StridePhase * Sprint->GetPlayLength(), Output);
			return;
		}
		const float JogLength = Jog ? Jog->GetPlayLength() : 0.0f;
		SampleClip(Jog, StridePhase * JogLength, Output);
		if (Sprint && SprintWeight > 0.0f)
		{
			FPoseContext SprintPose(Output);
			SampleClip(Sprint, StridePhase * Sprint->GetPlayLength(), SprintPose);
			BlendPose(Output.Pose, SprintPose.Pose, SprintWeight);
		}
	}

	/** Copies Root and every bone below it, placing Root at RootTarget in mesh space. */
	void LayerChain(FCompactPose& Pose, const FCompactPose& Source, FCompactPoseBoneIndex Root, const FTransform& RootTarget, float Weight)
	{
		const int32 Count = Pose.GetNumBones();
		TArray<bool, TInlineAllocator<128>> InChain;
		InChain.Init(false, Count);
		InChain[Root.GetInt()] = true;
		BlendBone(Pose[Root], RootTarget.GetRelativeTransform(MeshSpace(Pose, Pose.GetParentBoneIndex(Root))), Weight);
		for (int32 Index = Root.GetInt() + 1; Index < Count; ++Index)
		{
			const FCompactPoseBoneIndex Bone(Index);
			const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone);
			if (Parent.IsValid() && InChain[Parent.GetInt()])
			{
				InChain[Index] = true;
				BlendBone(Pose[Bone], Source[Bone], Weight);
			}
		}
	}

	/** Where an arm root goes so the arm keeps its authored place relative to an anchor bone. */
	FTransform CarryArm(const FCompactPose& Source, FCompactPoseBoneIndex Root, FCompactPoseBoneIndex Anchor, const FTransform& AnchorTarget)
	{
		return MeshSpace(Source, Root).GetRelativeTransform(MeshSpace(Source, Anchor)) * AnchorTarget;
	}
}

void FAstrosolSuitAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const UAstrosolSuitAnimInstance* SuitAnim = Cast<UAstrosolSuitAnimInstance>(InAnimInstance))
	{
		State = SuitAnim->State;
	}
	if (ToolBone.IsNone())
	{
		const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (const USkeletalMeshSocket* Socket = Asset ? Asset->FindSocket(TEXT("ToolSocket_R")) : nullptr)
		{
			ToolBone = Socket->BoneName;
			ToolLocal = FTransform(Socket->RelativeRotation, Socket->RelativeLocation);
		}
	}
}

void FAstrosolSuitAnimProxy::SampleBlendSpace(const UBlendSpace* Space, float CenterTime, const UAnimSequence* SprintClip, FPoseContext& Output)
{
	using namespace AstrosolSuitAnim;
	TArray<FBlendSampleData> Samples;
	int32 Triangle = INDEX_NONE;
	if (Space)
	{
		Space->GetSamplesFromBlendInput(FVector(State.Move.X, State.Move.Y, 0.0), Samples, Triangle, true);
	}
	if (Samples.IsEmpty())
	{
		if (Space && !bLoggedEmptyBlend)
		{
			bLoggedEmptyBlend = true;
			AstrosolLogFailure(TEXT("AstrosolSuit blend space"), TEXT("FAstrosolSuitAnimProxy::SampleBlendSpace"),
				FString::Printf(TEXT("%s gave no samples, so the suit shows its rest pose"), *Space->GetName()));
		}
		Output.ResetToRefPose();
		return;
	}
	for (FBlendSampleData& Sample : Samples)
	{
		const FBlendSample& Source = Space->GetBlendSample(Sample.SampleDataIndex);
		const float Length = Source.Animation ? Source.Animation->GetPlayLength() : 0.0f;
		// The standing clip keeps its own slow clock. Every jog clip shares one stride.
		Sample.Time = Source.SampleValue.IsNearlyZero() ? FMath::Fmod(CenterTime, FMath::Max(Length, 0.01f)) : State.StridePhase * Length;
		Sample.PreviousTime = Sample.Time;
	}

	int32 ForwardIndex = INDEX_NONE;
	float ForwardWeight = 0.0f;
	const UAnimSequence* ForwardJog = nullptr;
	if (State.SprintWeight > 0.0f && SprintClip)
	{
		for (int32 Index = 0; Index < Samples.Num(); ++Index)
		{
			const FBlendSample& Source = Space->GetBlendSample(Samples[Index].SampleDataIndex);
			if (IsForwardJogSample(Source))
			{
				ForwardIndex = Index;
				ForwardWeight = Samples[Index].GetClampedWeight();
				ForwardJog = Source.Animation;
				break;
			}
		}
	}

	if (ForwardIndex == INDEX_NONE || ForwardWeight <= 0.0f)
	{
		FAnimationPoseData PoseData(Output);
		Space->GetAnimationPose(Samples, FAnimExtractContext(0.0, false), PoseData);
		return;
	}

	FPoseContext Mixed(Output);
	SampleForwardWithSprint(ForwardJog, SprintClip, State.SprintWeight, State.StridePhase, Mixed);
	if (ForwardWeight >= 1.0f - KINDA_SMALL_NUMBER)
	{
		Output.Pose.CopyBonesFrom(Mixed.Pose);
		return;
	}

	Samples[ForwardIndex].TotalWeight = 0.0f;
	Samples.RemoveAll([](const FBlendSampleData& Sample) { return Sample.TotalWeight <= KINDA_SMALL_NUMBER; });
	if (Samples.IsEmpty())
	{
		Output.Pose.CopyBonesFrom(Mixed.Pose);
		return;
	}
	FBlendSampleData::NormalizeDataWeight(Samples);
	FAnimationPoseData PoseData(Output);
	Space->GetAnimationPose(Samples, FAnimExtractContext(0.0, false), PoseData);
	BlendPose(Output.Pose, Mixed.Pose, ForwardWeight);
}

void FAstrosolSuitAnimProxy::SampleBody(const FAstrosolSuitBodyPose& Body, FPoseContext& Output)
{
	if (Body.Clip)
	{
		AstrosolSuitAnim::SampleClip(Body.Clip, Body.Time, Output);
	}
	else
	{
		SampleBlendSpace(State.Locomotion, State.IdleTime, State.Sprint, Output);
	}
}

bool FAstrosolSuitAnimProxy::Evaluate(FPoseContext& Output)
{
	using namespace AstrosolSuitAnim;

	SampleBody(State.Body, Output);
	if (State.BodyBlend < 1.0f)
	{
		FPoseContext Previous(Output);
		SampleBody(State.PreviousBody, Previous);
		BlendPose(Previous.Pose, Output.Pose, State.BodyBlend);
		Output.Pose.CopyBonesFrom(Previous.Pose);
	}

	FCompactPose& Pose = Output.Pose;
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const FCompactPoseBoneIndex Helmet = FindBone(Bones, TEXT("helmet"));
	const FCompactPoseBoneIndex Camera = FindBone(Bones, TEXT("camera"));
	const FCompactPoseBoneIndex Shade = FindBone(Bones, TEXT("sunshade"));
	const FCompactPoseBoneIndex ArmL = FindBone(Bones, TEXT("clavicle_l"));
	const FCompactPoseBoneIndex ArmR = FindBone(Bones, TEXT("clavicle_r"));
	if (!Helmet.IsValid() || !Camera.IsValid() || !Shade.IsValid() || !ArmL.IsValid() || !ArmR.IsValid())
	{
		if (!bLoggedMissingBones)
		{
			bLoggedMissingBones = true;
			AstrosolLogFailure(TEXT("AstrosolSuit bones"), TEXT("FAstrosolSuitAnimProxy::Evaluate"),
				TEXT("A helmet, camera, sunshade, or clavicle bone is missing, so arms and look cannot be posed"));
		}
		return true;
	}

	// Turn the helmet about the eye, so the eye stays put and the visor stays centered.
	const FVector Eye = MeshSpace(Pose, Camera).GetLocation();
	if (State.LookWeight > 0.0f)
	{
		FTransform HelmetTarget = MeshSpace(Pose, Helmet);
		const FQuat Look = LookRotation(State.HelmetPitch, State.HelmetYaw);
		const FTransform CameraLocal = Pose[Camera];
		const FVector HelmetAt = Eye - Look.RotateVector(CameraLocal.GetLocation());
		HelmetTarget.SetLocation(FMath::Lerp(HelmetTarget.GetLocation(), HelmetAt, static_cast<double>(State.LookWeight)));
		HelmetTarget.SetRotation(FQuat::Slerp(HelmetTarget.GetRotation(), Look, State.LookWeight).GetNormalized());
		SetMeshSpace(Pose, Helmet, HelmetTarget);
	}

	const FTransform View(LookRotation(State.LookPitch, 0.0f), Eye);
	FPoseContext Layer(Output);

	if (State.HoldClip && State.HoldWeight > 0.0f)
	{
		SampleClip(State.HoldClip, 0.0f, Layer);
		LayerChain(Pose, Layer.Pose, ArmR, CarryArm(Layer.Pose, ArmR, Camera, View), State.HoldWeight);

		const FCompactPoseBoneIndex Shoulder = FindBone(Bones, TEXT("upperarm_r"));
		const FCompactPoseBoneIndex Hand = ToolBone.IsNone() ? FCompactPoseBoneIndex(INDEX_NONE) : FindBone(Bones, ToolBone);
		if (State.AimWeight > 0.0f && Shoulder.IsValid() && Hand.IsValid())
		{
			FTransform ShoulderAt = MeshSpace(Pose, Shoulder);
			const FTransform Tool = ToolLocal * MeshSpace(Pose, Hand);
			const FVector Barrel = Tool.GetUnitAxis(EAxis::X);
			FQuat Turn = FQuat::Identity;
			// The muzzle moves as the arm turns, so refine the turn a few times.
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				const FVector Muzzle = ShoulderAt.GetLocation() + Turn.RotateVector(Tool.TransformPosition(State.AimMuzzle) - ShoulderAt.GetLocation());
				const FVector Wanted = (State.AimTarget - Muzzle).GetSafeNormal();
				if (Wanted.IsNearlyZero())
				{
					break;
				}
				Turn = FQuat::FindBetweenNormals(Barrel, Wanted);
			}
			const float Angle = Turn.GetAngle();
			const float Limit = FMath::DegreesToRadians(MaxAimDeg);
			const float Share = (Angle > Limit ? Limit / Angle : 1.0f) * State.AimWeight * State.HoldWeight;
			ShoulderAt.SetRotation((FQuat::Slerp(FQuat::Identity, Turn, Share) * ShoulderAt.GetRotation()).GetNormalized());
			SetMeshSpace(Pose, Shoulder, ShoulderAt);
		}
	}

	if (State.WristClip && State.WristWeight > 0.0f)
	{
		SampleClip(State.WristClip, State.WristTime, Layer);
		FTransform ArmTarget = CarryArm(Layer.Pose, ArmL, Camera, View);
		if (State.WristLocomotion && State.WristMoveWeight > 0.0f)
		{
			FPoseContext Moving(Output);
			SampleBlendSpace(State.WristLocomotion, State.WristHoldTime, State.WristSprint, Moving);
			const FTransform MovingTarget = CarryArm(Moving.Pose, ArmL, Camera, View);
			ArmTarget.BlendWith(MovingTarget, State.WristMoveWeight);
			BlendPose(Layer.Pose, Moving.Pose, State.WristMoveWeight);
		}
		LayerChain(Pose, Layer.Pose, ArmL, ArmTarget, State.WristWeight);
	}

	if (State.VisorClip)
	{
		SampleClip(State.VisorClip, State.VisorTime, Layer);
		Pose[Shade] = Layer.Pose[Shade];
		if (State.VisorWeight > 0.0f)
		{
			LayerChain(Pose, Layer.Pose, ArmL, CarryArm(Layer.Pose, ArmL, Helmet, MeshSpace(Pose, Helmet)), State.VisorWeight);
		}
	}

	Pose.NormalizeRotations();
	return true;
}

void UAstrosolSuitAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	// The suit component reads the sockets in the same frame it poses them.
	bUseMultiThreadedAnimationUpdate = false;
}

FAnimInstanceProxy* UAstrosolSuitAnimInstance::CreateAnimInstanceProxy()
{
	return new FAstrosolSuitAnimProxy(this);
}

void UAstrosolSuitAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}
