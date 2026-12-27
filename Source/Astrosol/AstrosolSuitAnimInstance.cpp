#include "AstrosolSuitAnimInstance.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "BonePose.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"

namespace AstrosolSuitAnim
{
	const FName HoldBones[] = {
		TEXT("Shoulder_L"), TEXT("UpperArm_L"), TEXT("Forearm_L"), TEXT("Hand_L"),
		TEXT("Shoulder_R"), TEXT("UpperArm_R"), TEXT("Forearm_R"), TEXT("Hand_R"),
	};
	const FName VisorBones[] = {
		TEXT("Shoulder_R"), TEXT("UpperArm_R"), TEXT("Forearm_R"), TEXT("Hand_R"), TEXT("Visor"),
	};
	const FName ParkedVisorBones[] = {
		TEXT("Visor"),
	};

	// hold_tool Hand_R times this local turn puts ToolSocket_R on the authored
	// hold: muzzle +X forward, up +Z. The imported rest socket copied HandSocket_R
	// and pointed the converter to the character's right.
	const FQuat ToolSocketHoldLocal = FQuat(-0.14994533f, -0.56943251f, -0.44000131f, 0.67798378f).GetNormalized();
	constexpr float ConverterShoulderAimDeg = 40.0f;
	constexpr float ConverterUpperAimDeg = 50.0f;
	constexpr float ConverterAimMinDistCm = 8.0f;
	constexpr float ConverterAimSmoothSec = 0.08f;
	constexpr float ConverterAimYawFlipDeg = 90.0f;
	// Horizontal remainder of a unit heading. The old game uses 0.05 so a steep
	// look can fall back to camera or body heading. This is not a centimeter length.
	constexpr float ConverterAimHorizMin = 0.05f;

	void CopyNamedBones(FCompactPose& Dest, const FCompactPose& Source, const FBoneContainer& Bones, const FName* Names, int32 Count)
	{
		const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 MeshIndex = Ref.FindBoneIndex(Names[Index]);
			if (MeshIndex == INDEX_NONE)
			{
				continue;
			}
			const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (Compact.IsValid())
			{
				Dest[Compact] = Source[Compact];
			}
		}
	}

	void ExtractSequence(UAnimSequence* Sequence, float Time, FPoseContext& Output)
	{
		if (!Sequence)
		{
			Output.ResetToRefPose();
			return;
		}

		FAnimationPoseData PoseData(Output);
		const float Length = Sequence->GetPlayLength();
		const float Clamped = Length > 0.0f ? FMath::Clamp(Time, 0.0f, Length) : 0.0f;
		Sequence->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(Clamped), true));
	}

	FTransform ComponentSpace(const FCompactPose& Pose, const FBoneContainer& Bones, FCompactPoseBoneIndex Bone)
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<32>> Chain;
		for (FCompactPoseBoneIndex Index = Bone; Index.IsValid(); Index = Bones.GetParentBoneIndex(Index))
		{
			Chain.Add(Index);
		}

		FTransform CS = FTransform::Identity;
		for (int32 ChainIndex = Chain.Num() - 1; ChainIndex >= 0; --ChainIndex)
		{
			CS = Pose[Chain[ChainIndex]] * CS;
		}
		return CS;
	}

	FCompactPoseBoneIndex FindCompactBone(const FBoneContainer& Bones, const TCHAR* UnderscoreName, const TCHAR* DotName)
	{
		const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
		int32 MeshIndex = Ref.FindBoneIndex(UnderscoreName);
		if (MeshIndex == INDEX_NONE && DotName)
		{
			MeshIndex = Ref.FindBoneIndex(DotName);
		}
		if (MeshIndex == INDEX_NONE)
		{
			return FCompactPoseBoneIndex(INDEX_NONE);
		}
		return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}

	FVector HorizontalOn(const FVector& Direction, const FVector& Axis)
	{
		if (Axis.SizeSquared() < 0.0000001f)
		{
			return FVector::ZeroVector;
		}
		const FVector AxisN = Axis.GetSafeNormal();
		return Direction - AxisN * FVector::DotProduct(Direction, AxisN);
	}

	float SignedAngleAround(const FVector& FromDir, const FVector& ToDir, const FVector& Axis)
	{
		if (Axis.SizeSquared() < 0.0000001f)
		{
			return 0.0f;
		}
		const FVector AxisN = Axis.GetSafeNormal();
		FVector FromP = FromDir - AxisN * FVector::DotProduct(FromDir, AxisN);
		FVector ToP = ToDir - AxisN * FVector::DotProduct(ToDir, AxisN);
		if (FromP.SizeSquared() < 0.000001f || ToP.SizeSquared() < 0.000001f)
		{
			return 0.0f;
		}
		FromP.Normalize();
		ToP.Normalize();
		return FMath::Atan2(
			FVector::DotProduct(FVector::CrossProduct(FromP, ToP), AxisN),
			FMath::Clamp(FVector::DotProduct(FromP, ToP), -1.0f, 1.0f));
	}

	float LerpAngleRadians(float From, float To, float Weight)
	{
		return From + FMath::FindDeltaAngleRadians(From, To) * Weight;
	}

	bool ToolSocketWorld(
		const FCompactPose& Pose,
		const FBoneContainer& Bones,
		const FTransform& MeshWorld,
		FName SocketBone,
		const FTransform& SocketLocal,
		FTransform& OutWorld)
	{
		if (SocketBone.IsNone())
		{
			return false;
		}
		const FCompactPoseBoneIndex Compact = FindCompactBone(Bones, *SocketBone.ToString(), nullptr);
		if (!Compact.IsValid())
		{
			const int32 MeshIndex = Bones.GetReferenceSkeleton().FindBoneIndex(SocketBone);
			if (MeshIndex == INDEX_NONE)
			{
				return false;
			}
			const FCompactPoseBoneIndex Retry = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (!Retry.IsValid())
			{
				return false;
			}
			// Unreal A * B applies A first, then B. Socket local, then bone
			// component space, then the mesh world. MeshWorld * SocketCS put
			// the muzzle in the wrong place as soon as the body yawed.
			OutWorld = (SocketLocal * ComponentSpace(Pose, Bones, Retry)) * MeshWorld;
			return true;
		}
		OutWorld = (SocketLocal * ComponentSpace(Pose, Bones, Compact)) * MeshWorld;
		return true;
	}

	FVector ToolForward(
		const FCompactPose& Pose,
		const FBoneContainer& Bones,
		const FTransform& MeshWorld,
		FName SocketBone,
		const FTransform& SocketLocal,
		const FVector& MuzzleLocal)
	{
		FTransform SocketWorld;
		if (!ToolSocketWorld(Pose, Bones, MeshWorld, SocketBone, SocketLocal, SocketWorld))
		{
			return FVector::ZeroVector;
		}
		const FVector SocketLoc = SocketWorld.GetLocation();
		const FVector MuzzleLoc = SocketWorld.TransformPosition(MuzzleLocal);
		const FVector Along = MuzzleLoc - SocketLoc;
		if (Along.SizeSquared() >= 0.000001f)
		{
			return Along.GetSafeNormal();
		}
		const FVector PlusX = SocketWorld.GetUnitAxis(EAxis::X);
		if (PlusX.SizeSquared() >= 0.000001f)
		{
			return PlusX.GetSafeNormal();
		}
		const FVector MinusZ = -SocketWorld.GetUnitAxis(EAxis::Z);
		if (MinusZ.SizeSquared() >= 0.000001f)
		{
			return MinusZ.GetSafeNormal();
		}
		return FVector::ZeroVector;
	}

	FVector ToolAimOrigin(
		const FCompactPose& Pose,
		const FBoneContainer& Bones,
		const FTransform& MeshWorld,
		FName SocketBone,
		const FTransform& SocketLocal,
		const FVector& MuzzleLocal,
		const FVector& Fallback)
	{
		FTransform SocketWorld;
		if (!ToolSocketWorld(Pose, Bones, MeshWorld, SocketBone, SocketLocal, SocketWorld))
		{
			return Fallback;
		}
		if (!MuzzleLocal.IsNearlyZero())
		{
			return SocketWorld.TransformPosition(MuzzleLocal);
		}
		return SocketWorld.GetLocation();
	}

	FVector ToolHoldUp(
		const FCompactPose& Pose,
		const FBoneContainer& Bones,
		const FTransform& MeshWorld,
		FName SocketBone,
		const FTransform& SocketLocal,
		const FVector& Forward,
		bool& bLoggedHoldUp)
	{
		FVector Up = FVector::UpVector;
		FTransform SocketWorld;
		if (ToolSocketWorld(Pose, Bones, MeshWorld, SocketBone, SocketLocal, SocketWorld))
		{
			// Unreal converter up is local +Z after the held-mesh align. Godot used +Y.
			const FVector SocketUp = SocketWorld.GetUnitAxis(EAxis::Z);
			if (SocketUp.SizeSquared() >= 0.000001f)
			{
				Up = SocketUp;
			}
		}
		Up = Up - Forward * FVector::DotProduct(Up, Forward);
		if (Up.SizeSquared() < 0.000001f)
		{
			Up = FVector::UpVector - Forward * FVector::DotProduct(FVector::UpVector, Forward);
		}
		if (Up.SizeSquared() < 0.000001f)
		{
			Up = FVector::RightVector - Forward * FVector::DotProduct(FVector::RightVector, Forward);
		}
		if (Up.SizeSquared() < 0.000001f)
		{
			if (!bLoggedHoldUp)
			{
				bLoggedHoldUp = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit converter aim hold up"),
					TEXT("FAstrosolSuitAnimProxy::Evaluate"),
					TEXT("Hold-pose converter up is degenerate, so aim keeps world up as the roll reference"));
			}
			return FVector::UpVector;
		}
		return Up.GetSafeNormal();
	}

	void ApplyBoneWorldTurnKeepHold(
		FPoseContext& Output,
		const FBoneContainer& Bones,
		FCompactPoseBoneIndex Bone,
		const FQuat& Turn,
		const FTransform& MeshWorld,
		bool& bLoggedBoneBasis)
	{
		if (!Bone.IsValid() || Turn.GetAngle() <= 0.00001f)
		{
			return;
		}

		const FTransform BoneCS = ComponentSpace(Output.Pose, Bones, Bone);
		const FQuat WorldRot = MeshWorld.TransformRotation(BoneCS.GetRotation()).GetNormalized();
		if (WorldRot.GetAxisX().SizeSquared() < 0.000001f)
		{
			if (!bLoggedBoneBasis)
			{
				bLoggedBoneBasis = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit converter aim bone basis"),
					TEXT("FAstrosolSuitAnimProxy::Evaluate"),
					TEXT("Shoulder_R or UpperArm_R world basis is degenerate, so converter aim cannot turn that bone"));
			}
			return;
		}

		const FQuat TurnedWorld = (Turn.GetNormalized() * WorldRot).GetNormalized();
		const FQuat TurnedCS = MeshWorld.InverseTransformRotation(TurnedWorld).GetNormalized();
		const FCompactPoseBoneIndex ParentCompact = Bones.GetParentBoneIndex(Bone);
		const FQuat ParentCS = ParentCompact.IsValid()
			? ComponentSpace(Output.Pose, Bones, ParentCompact).GetRotation()
			: FQuat::Identity;
		Output.Pose[Bone].SetRotation((ParentCS.Inverse() * TurnedCS).GetNormalized());
	}
}

void FAstrosolSuitAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	if (const UAstrosolSuitAnimInstance* SuitAnim = Cast<UAstrosolSuitAnimInstance>(InAnimInstance))
	{
		BodySequence = SuitAnim->BodySequence;
		HoldSequence = SuitAnim->HoldSequence;
		VisorSequence = SuitAnim->VisorSequence;
		BodyTime = SuitAnim->BodyTime;
		VisorTime = SuitAnim->VisorTime;
		bHoldTool = SuitAnim->bHoldTool;
		bVisorOverlay = SuitAnim->bVisorOverlay;
		bVisorBusy = SuitAnim->bVisorBusy;
		bFallDamagePlaying = SuitAnim->bFallDamagePlaying;
		HelmetYawLagDeg = SuitAnim->HelmetYawLagDeg;
		HelmetPitchDeg = SuitAnim->HelmetPitchDeg;
		bConverterArmAim = SuitAnim->bConverterArmAim;
		bResetConverterAim = SuitAnim->bResetConverterAim;
		ConverterAimPoint = SuitAnim->ConverterAimPoint;
		ConverterMuzzleLocal = SuitAnim->ConverterMuzzleLocal;
		ConverterAimDelta = SuitAnim->ConverterAimDelta;
	}

	// Suit tick poses hold_tool first and defers aim until mining publishes the
	// crosshair. That first pose sets bResetConverterAim / clears bConverterArmAim.
	// Keep the eased shoulder and upper-arm turn across that pose, or the 0.08 s
	// ease restarts from hold_tool every frame and the arm never leaves the hold.
	// Pause still clears the ease: visor_down / visor_up, or the converter is away.
	if (bVisorBusy || !bHoldTool)
	{
		ShoulderAimYaw = 0.0f;
		ShoulderAimPitch = 0.0f;
		UpperAimYaw = 0.0f;
		UpperAimPitch = 0.0f;
		bConverterAimLive = false;
	}

	MeshWorld = FTransform::Identity;
	AimYawUp = FVector::UpVector;
	AimBodyForward = FVector::ForwardVector;
	AimLookForward = FVector::ForwardVector;
	ToolSocketBone = NAME_None;
	ToolSocketLocal = FTransform::Identity;
	bHaveToolSocket = false;

	if (USkeletalMeshComponent* MeshComp = GetSkelMeshComponent())
	{
		MeshWorld = MeshComp->GetComponentTransform();
		if (AActor* Owner = MeshComp->GetOwner())
		{
			AimYawUp = Owner->GetActorUpVector();
			AimBodyForward = Owner->GetActorForwardVector();
			AimLookForward = AimBodyForward;
			if (const AAstrosolCharacter* Character = Cast<AAstrosolCharacter>(Owner))
			{
				if (const UCameraComponent* Camera = Character->GetFirstPersonCamera())
				{
					const FVector Look = Camera->GetForwardVector();
					if (!Look.IsNearlyZero())
					{
						AimLookForward = Look;
					}
				}
			}
		}

		if (USkeletalMesh* MeshAsset = MeshComp->GetSkeletalMeshAsset())
		{
			if (MeshComp->GetBoneIndex(TEXT("ToolSocket_R")) != INDEX_NONE)
			{
				ToolSocketBone = TEXT("ToolSocket_R");
				ToolSocketLocal = FTransform::Identity;
				bHaveToolSocket = true;
			}
			else if (MeshComp->GetBoneIndex(TEXT("ToolSocket.R")) != INDEX_NONE)
			{
				ToolSocketBone = TEXT("ToolSocket.R");
				ToolSocketLocal = FTransform::Identity;
				bHaveToolSocket = true;
			}
			else if (const USkeletalMeshSocket* Socket = MeshAsset->FindSocket(TEXT("ToolSocket_R")))
			{
				ToolSocketBone = Socket->BoneName;
				ToolSocketLocal = FTransform(Socket->RelativeRotation, Socket->RelativeLocation, Socket->RelativeScale);
				bHaveToolSocket = true;
			}
			else if (const USkeletalMeshSocket* SocketDot = MeshAsset->FindSocket(TEXT("ToolSocket.R")))
			{
				ToolSocketBone = SocketDot->BoneName;
				ToolSocketLocal = FTransform(SocketDot->RelativeRotation, SocketDot->RelativeLocation, SocketDot->RelativeScale);
				bHaveToolSocket = true;
			}
		}
	}
}

bool FAstrosolSuitAnimProxy::Evaluate(FPoseContext& Output)
{
	AstrosolSuitAnim::ExtractSequence(BodySequence, BodyTime, Output);

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (bVisorOverlay && VisorSequence)
	{
		FPoseContext VisorPose(Output);
		AstrosolSuitAnim::ExtractSequence(VisorSequence, VisorTime, VisorPose);
		if (bVisorBusy)
		{
			AstrosolSuitAnim::CopyNamedBones(
				Output.Pose,
				VisorPose.Pose,
				Bones,
				AstrosolSuitAnim::VisorBones,
				UE_ARRAY_COUNT(AstrosolSuitAnim::VisorBones));
		}
		else
		{
			// Parked shade stays on the Visor bone. The visor clip's right arm
			// must not replace hold_tool or locomotion after the slide finishes.
			AstrosolSuitAnim::CopyNamedBones(
				Output.Pose,
				VisorPose.Pose,
				Bones,
				AstrosolSuitAnim::ParkedVisorBones,
				UE_ARRAY_COUNT(AstrosolSuitAnim::ParkedVisorBones));
		}
	}

	FPoseContext HoldPose(Output);
	const bool bHaveHoldPose = HoldSequence != nullptr;
	if (bHaveHoldPose)
	{
		AstrosolSuitAnim::ExtractSequence(HoldSequence, 0.0f, HoldPose);
	}
	if (bHoldTool && bHaveHoldPose && !bVisorBusy)
	{
		AstrosolSuitAnim::CopyNamedBones(
			Output.Pose,
			HoldPose.Pose,
			Bones,
			AstrosolSuitAnim::HoldBones,
			UE_ARRAY_COUNT(AstrosolSuitAnim::HoldBones));
	}

	{
		const FCompactPoseBoneIndex ToolCompact = AstrosolSuitAnim::FindCompactBone(Bones, TEXT("ToolSocket_R"), TEXT("ToolSocket.R"));
		if (ToolCompact.IsValid())
		{
			Output.Pose[ToolCompact].SetRotation(AstrosolSuitAnim::ToolSocketHoldLocal);
		}
		else if (!bLoggedMissingAimSocket)
		{
			bLoggedMissingAimSocket = true;
			AstrosolLogFailure(
				TEXT("AstrosolSuit ToolSocket_R"),
				TEXT("FAstrosolSuitAnimProxy::Evaluate"),
				TEXT("ToolSocket_R bone is missing, so the held converter cannot sit on the authored hold"));
		}
	}

	if (!bFallDamagePlaying)
	{
		const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
		const int32 NeckMesh = Ref.FindBoneIndex(TEXT("Neck"));
		const FCompactPoseBoneIndex NeckCompact = NeckMesh != INDEX_NONE
			? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(NeckMesh))
			: FCompactPoseBoneIndex(INDEX_NONE);
		const int32 HeadMesh = Ref.FindBoneIndex(TEXT("Head"));
		const FCompactPoseBoneIndex HeadCompact = HeadMesh != INDEX_NONE
			? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HeadMesh))
			: FCompactPoseBoneIndex(INDEX_NONE);
		if (!NeckCompact.IsValid())
		{
			if (!bLoggedMissingNeck)
			{
				bLoggedMissingNeck = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit Neck look"),
					TEXT("FAstrosolSuitAnimProxy::Evaluate"),
					TEXT("Neck bone is missing, so the helmet cannot nod with look"));
			}
		}
		else
		{
			// Walk clips lean the chest and pitch Head. Hold Neck and Head on the
			// hold_tool rest rotations so the helmet stays on the lagged look.
			// Keep clip translations so CameraSocket walk bob still moves the eye.
			if (!bHaveHoldPose)
			{
				HoldPose.ResetToRefPose();
				if (!bLoggedMissingHoldRest)
				{
					bLoggedMissingHoldRest = true;
					AstrosolLogFailure(
						TEXT("AstrosolSuit helmet rest"),
						TEXT("FAstrosolSuitAnimProxy::Evaluate"),
						TEXT("hold_tool is missing, so the helmet rest pose falls back to the reference pose"));
				}
			}

			if (HeadCompact.IsValid())
			{
				Output.Pose[HeadCompact].SetRotation(HoldPose.Pose[HeadCompact].GetRotation());
			}
			else if (!bLoggedMissingHead)
			{
				bLoggedMissingHead = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit Head look"),
					TEXT("FAstrosolSuitAnimProxy::Evaluate"),
					TEXT("Head bone is missing, so walk Head keys cannot be held off the visor"));
			}

			FTransform& Neck = Output.Pose[NeckCompact];
			const FCompactPoseBoneIndex ParentCompact = Bones.GetParentBoneIndex(NeckCompact);
			const FTransform ParentCS = ParentCompact.IsValid()
				? AstrosolSuitAnim::ComponentSpace(Output.Pose, Bones, ParentCompact)
				: FTransform::Identity;
			const FTransform RestNeckCS = AstrosolSuitAnim::ComponentSpace(HoldPose.Pose, Bones, NeckCompact);

			// Imported Neck parent axes are not Unreal character axes: local Y is up
			// and local Z is back. Apply the Godot helmet look in mesh space instead:
			// yaw around component up, then nod around the lagged right axis.
			// Build that look from the hold_tool Neck, not the walked chest, so lean
			// cannot carry the visor.
			const FQuat YawTurn(FVector::UpVector, FMath::DegreesToRadians(HelmetYawLagDeg));
			FVector LaggedRight = YawTurn.RotateVector(FVector::RightVector);
			if (!LaggedRight.Normalize())
			{
				if (!bLoggedDegeneratePitchAxis)
				{
					bLoggedDegeneratePitchAxis = true;
					AstrosolLogFailure(
						TEXT("AstrosolSuit helmet pitch axis"),
						TEXT("FAstrosolSuitAnimProxy::Evaluate"),
						TEXT("Lagged helmet right axis is degenerate, so the helmet cannot nod"));
				}
			}
			else
			{
				// Unreal positive pitch looks up, which is a negative turn around +Y.
				const FQuat Nod(LaggedRight, FMath::DegreesToRadians(-HelmetPitchDeg));
				const FQuat Nodded = (Nod * YawTurn * RestNeckCS.GetRotation()).GetNormalized();
				Neck.SetRotation((ParentCS.GetRotation().Inverse() * Nodded).GetNormalized());
			}
		}
	}

	if (bConverterArmAim && bHoldTool && !bVisorBusy)
	{
		const FCompactPoseBoneIndex ShoulderCompact = AstrosolSuitAnim::FindCompactBone(Bones, TEXT("Shoulder_R"), TEXT("Shoulder.R"));
		const FCompactPoseBoneIndex UpperCompact = AstrosolSuitAnim::FindCompactBone(Bones, TEXT("UpperArm_R"), TEXT("UpperArm.R"));
		if (!ShoulderCompact.IsValid() || !UpperCompact.IsValid())
		{
			ShoulderAimYaw = 0.0f;
			ShoulderAimPitch = 0.0f;
			UpperAimYaw = 0.0f;
			UpperAimPitch = 0.0f;
			bConverterAimLive = false;
			if (!bLoggedMissingAimBones)
			{
				bLoggedMissingAimBones = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit converter aim bones"),
					TEXT("FAstrosolSuitAnimProxy::Evaluate"),
					TEXT("Shoulder_R or UpperArm_R is missing, so the converter cannot aim at the crosshair"));
			}
		}
		else if (!bHaveToolSocket)
		{
			ShoulderAimYaw = 0.0f;
			ShoulderAimPitch = 0.0f;
			UpperAimYaw = 0.0f;
			UpperAimPitch = 0.0f;
			bConverterAimLive = false;
			if (!bLoggedMissingAimSocket)
			{
				bLoggedMissingAimSocket = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit converter aim socket"),
					TEXT("FAstrosolSuitAnimProxy::Evaluate"),
					TEXT("ToolSocket_R is missing, so the converter cannot aim at the crosshair"));
			}
		}
		else
		{
			auto CurrentForward = [&]() -> FVector
			{
				return AstrosolSuitAnim::ToolForward(
					Output.Pose,
					Bones,
					MeshWorld,
					ToolSocketBone,
					ToolSocketLocal,
					ConverterMuzzleLocal);
			};
			auto CurrentHoldUp = [&](const FVector& Forward) -> FVector
			{
				return AstrosolSuitAnim::ToolHoldUp(
					Output.Pose,
					Bones,
					MeshWorld,
					ToolSocketBone,
					ToolSocketLocal,
					Forward,
					bLoggedAimHoldUp);
			};
			auto ClampYawToRightSide = [&](const FVector& Current, float Yaw) -> float
			{
				FVector BodyFwd = AstrosolSuitAnim::HorizontalOn(AimBodyForward, AimYawUp);
				if (BodyFwd.SizeSquared() < 0.000001f)
				{
					return Yaw;
				}
				BodyFwd.Normalize();
				FVector Yawed = Current;
				if (FMath::Abs(Yaw) > 0.00001f)
				{
					Yawed = FQuat(AimYawUp, Yaw).RotateVector(Current);
				}
				FVector Heading = AstrosolSuitAnim::HorizontalOn(Yawed, AimYawUp);
				if (Heading.SizeSquared() < 0.000001f)
				{
					return Yaw;
				}
				Heading.Normalize();
				const float HeadingErr = FMath::Atan2(
					FVector::DotProduct(FVector::CrossProduct(BodyFwd, Heading), AimYawUp),
					FMath::Clamp(FVector::DotProduct(BodyFwd, Heading), -1.0f, 1.0f));
				const float SideLimit = FMath::DegreesToRadians(AstrosolSuitAnim::ConverterAimYawFlipDeg);
				if (FMath::Abs(HeadingErr) <= SideLimit)
				{
					return Yaw;
				}
				if (!bLoggedAimRightSide)
				{
					bLoggedAimRightSide = true;
					AstrosolLogFailure(
						TEXT("AstrosolSuit converter aim right side"),
						TEXT("FAstrosolSuitAnimProxy::Evaluate"),
						TEXT("Converter aim heading left the right side of the body, so that yaw is cut back to the look side"));
				}
				const float KeepErr = FMath::Clamp(HeadingErr, -SideLimit, SideLimit);
				return Yaw + (KeepErr - HeadingErr);
			};
			auto StableAimYaw = [&](const FVector& Current, const FVector& Desired, float PreviousYaw) -> float
			{
				FVector FromP = AstrosolSuitAnim::HorizontalOn(Current, AimYawUp);
				FVector ToP = AstrosolSuitAnim::HorizontalOn(Desired, AimYawUp);
				if (ToP.Size() < AstrosolSuitAnim::ConverterAimHorizMin)
				{
					ToP = AstrosolSuitAnim::HorizontalOn(AimLookForward, AimYawUp);
				}
				if (ToP.Size() < AstrosolSuitAnim::ConverterAimHorizMin)
				{
					ToP = AstrosolSuitAnim::HorizontalOn(AimBodyForward, AimYawUp);
				}
				if (FromP.Size() < AstrosolSuitAnim::ConverterAimHorizMin)
				{
					FromP = AstrosolSuitAnim::HorizontalOn(AimBodyForward, AimYawUp);
				}
				if (FromP.SizeSquared() < 0.000001f || ToP.SizeSquared() < 0.000001f)
				{
					if (!bLoggedAimYawHoriz)
					{
						bLoggedAimYawHoriz = true;
						AstrosolLogFailure(
							TEXT("AstrosolSuit converter aim yaw horiz"),
							TEXT("FAstrosolSuitAnimProxy::Evaluate"),
							TEXT("Converter aim yaw has no stable horizontal heading, so the right arm keeps the last yaw"));
					}
					return PreviousYaw;
				}
				FromP.Normalize();
				ToP.Normalize();
				const float Yaw = FMath::Atan2(
					FVector::DotProduct(FVector::CrossProduct(FromP, ToP), AimYawUp),
					FMath::Clamp(FVector::DotProduct(FromP, ToP), -1.0f, 1.0f));
				const float FlipRad = FMath::DegreesToRadians(AstrosolSuitAnim::ConverterAimYawFlipDeg);
				if (FMath::Abs(Yaw) > FlipRad)
				{
					if (!bLoggedAimYawFlip)
					{
						bLoggedAimYawFlip = true;
						AstrosolLogFailure(
							TEXT("AstrosolSuit converter aim yaw flip"),
							TEXT("FAstrosolSuitAnimProxy::Evaluate"),
							TEXT("Converter aim signed yaw flipped past 90 degrees, so the right arm stays on the last stable yaw"));
					}
					return PreviousYaw;
				}
				if (bConverterAimLive && FMath::Abs(FMath::FindDeltaAngleRadians(PreviousYaw, Yaw)) > FlipRad)
				{
					if (!bLoggedAimYawJump)
					{
						bLoggedAimYawJump = true;
						AstrosolLogFailure(
							TEXT("AstrosolSuit converter aim yaw jump"),
							TEXT("FAstrosolSuitAnimProxy::Evaluate"),
							TEXT("Converter aim signed yaw jumped across the chest, so the right arm keeps the last stable yaw"));
					}
					return PreviousYaw;
				}
				return ClampYawToRightSide(Current, Yaw);
			};
			auto TurnFromYawPitch = [&](float Yaw, float Pitch, const FVector& Current, const FVector& HoldUp) -> FQuat
			{
				FQuat YawQ = FQuat::Identity;
				if (FMath::Abs(Yaw) > 0.00001f)
				{
					YawQ = FQuat(AimYawUp, Yaw);
				}
				const FVector Yawed = YawQ.RotateVector(Current).GetSafeNormal();
				FVector YawedUp = YawQ.RotateVector(HoldUp);
				YawedUp = YawedUp - Yawed * FVector::DotProduct(YawedUp, Yawed);
				if (YawedUp.SizeSquared() < 0.000001f)
				{
					YawedUp = AimYawUp - Yawed * FVector::DotProduct(AimYawUp, Yawed);
				}
				if (YawedUp.SizeSquared() < 0.000001f)
				{
					YawedUp = FVector::RightVector - Yawed * FVector::DotProduct(FVector::RightVector, Yawed);
				}
				if (YawedUp.SizeSquared() >= 0.000001f)
				{
					YawedUp.Normalize();
				}
				else
				{
					YawedUp = HoldUp;
				}
				FVector PitchAxis = FVector::CrossProduct(YawedUp, Yawed);
				if (PitchAxis.SizeSquared() < 0.0000001f)
				{
					PitchAxis = FVector::CrossProduct(AimYawUp, Yawed);
				}
				if (PitchAxis.SizeSquared() < 0.0000001f)
				{
					return YawQ.GetNormalized();
				}
				PitchAxis.Normalize();
				FQuat PitchQ = FQuat::Identity;
				if (FMath::Abs(Pitch) > 0.00001f)
				{
					PitchQ = FQuat(PitchAxis, Pitch);
				}
				return (PitchQ * YawQ).GetNormalized();
			};
			auto ClampYawPitch = [&](float Yaw, float Pitch, const FVector& Current, const FVector& HoldUp, float MaxDeg) -> FVector2D
			{
				if (Current.SizeSquared() < 0.000001f)
				{
					return FVector2D(Yaw, Pitch);
				}
				FQuat Turn = TurnFromYawPitch(Yaw, Pitch, Current, HoldUp);
				if (Turn.W < 0.0f)
				{
					Turn = FQuat(-Turn.X, -Turn.Y, -Turn.Z, -Turn.W);
				}
				const float Angle = Turn.GetAngle();
				const float MaxRad = FMath::DegreesToRadians(MaxDeg);
				if (Angle <= MaxRad || Angle <= 0.00001f)
				{
					return FVector2D(Yaw, Pitch);
				}
				const float Scale = MaxRad / Angle;
				return FVector2D(Yaw * Scale, Pitch * Scale);
			};
			auto TargetYawPitch = [&](float MaxDeg, float PreviousYaw) -> FVector2D
			{
				const FVector Current = CurrentForward();
				if (Current.SizeSquared() < 0.000001f)
				{
					if (!bLoggedAimForward)
					{
						bLoggedAimForward = true;
						AstrosolLogFailure(
							TEXT("AstrosolSuit converter aim forward"),
							TEXT("FAstrosolSuitAnimProxy::Evaluate"),
							TEXT("Converter muzzle forward is degenerate, so the converter cannot aim at the crosshair"));
					}
					return FVector2D(PreviousYaw, 0.0f);
				}
				const FVector From = AstrosolSuitAnim::ToolAimOrigin(
					Output.Pose,
					Bones,
					MeshWorld,
					ToolSocketBone,
					ToolSocketLocal,
					ConverterMuzzleLocal,
					ConverterAimPoint);
				const FVector ToTarget = ConverterAimPoint - From;
				if (ToTarget.Size() < AstrosolSuitAnim::ConverterAimMinDistCm)
				{
					return FVector2D::ZeroVector;
				}
				const FVector Desired = ToTarget.GetSafeNormal();
				if (FVector::DotProduct(Current, Desired) > 0.9995f)
				{
					return FVector2D::ZeroVector;
				}
				const FVector HoldUp = CurrentHoldUp(Current);
				const float Yaw = StableAimYaw(Current, Desired, PreviousYaw);
				FVector Yawed = Current;
				if (FMath::Abs(Yaw) > 0.00001f)
				{
					Yawed = FQuat(AimYawUp, Yaw).RotateVector(Current).GetSafeNormal();
				}
				FVector YawedUp = HoldUp;
				if (FMath::Abs(Yaw) > 0.00001f)
				{
					YawedUp = FQuat(AimYawUp, Yaw).RotateVector(HoldUp);
				}
				YawedUp = YawedUp - Yawed * FVector::DotProduct(YawedUp, Yawed);
				if (YawedUp.SizeSquared() < 0.000001f)
				{
					YawedUp = AimYawUp - Yawed * FVector::DotProduct(AimYawUp, Yawed);
				}
				if (YawedUp.SizeSquared() < 0.000001f)
				{
					YawedUp = FVector::RightVector - Yawed * FVector::DotProduct(FVector::RightVector, Yawed);
				}
				if (YawedUp.SizeSquared() >= 0.000001f)
				{
					YawedUp.Normalize();
				}
				else
				{
					YawedUp = HoldUp;
				}
				FVector PitchAxis = FVector::CrossProduct(YawedUp, Yawed);
				if (PitchAxis.SizeSquared() < 0.0000001f)
				{
					PitchAxis = FVector::CrossProduct(AimYawUp, Yawed);
				}
				if (PitchAxis.SizeSquared() < 0.0000001f)
				{
					PitchAxis = FVector::CrossProduct(Yawed, Desired);
				}
				float Pitch = 0.0f;
				if (PitchAxis.SizeSquared() < 0.0000001f)
				{
					if (FVector::DotProduct(Yawed, Desired) < -0.9995f && !bLoggedAimAxis)
					{
						bLoggedAimAxis = true;
						AstrosolLogFailure(
							TEXT("AstrosolSuit converter aim axis"),
							TEXT("FAstrosolSuitAnimProxy::Evaluate"),
							TEXT("Converter aim pitch axis is degenerate, so the right arm stays on the hold pose"));
					}
				}
				else
				{
					Pitch = AstrosolSuitAnim::SignedAngleAround(Yawed, Desired, PitchAxis.GetSafeNormal());
				}
				return ClampYawPitch(Yaw, Pitch, Current, HoldUp, MaxDeg);
			};
			auto ApplyYawThenPitch = [&](FCompactPoseBoneIndex Bone, float Yaw, float Pitch)
			{
				if (FMath::Abs(Yaw) > 0.00001f)
				{
					AstrosolSuitAnim::ApplyBoneWorldTurnKeepHold(
						Output,
						Bones,
						Bone,
						FQuat(AimYawUp, Yaw),
						MeshWorld,
						bLoggedAimBoneBasis);
				}
				if (FMath::Abs(Pitch) <= 0.00001f)
				{
					return;
				}
				const FVector Current = CurrentForward();
				if (Current.SizeSquared() < 0.000001f)
				{
					return;
				}
				const FVector HoldUp = CurrentHoldUp(Current);
				FVector PitchAxis = FVector::CrossProduct(HoldUp, Current);
				if (PitchAxis.SizeSquared() < 0.0000001f)
				{
					PitchAxis = FVector::CrossProduct(AimYawUp, Current);
				}
				if (PitchAxis.SizeSquared() < 0.0000001f)
				{
					if (!bLoggedAimPitchAxis)
					{
						bLoggedAimPitchAxis = true;
						AstrosolLogFailure(
							TEXT("AstrosolSuit converter aim pitch axis"),
							TEXT("FAstrosolSuitAnimProxy::Evaluate"),
							TEXT("Converter aim pitch axis is degenerate, so that bone keeps the yawed hold pose"));
					}
					return;
				}
				AstrosolSuitAnim::ApplyBoneWorldTurnKeepHold(
					Output,
					Bones,
					Bone,
					FQuat(PitchAxis.GetSafeNormal(), Pitch),
					MeshWorld,
					bLoggedAimBoneBasis);
			};
			auto AimBoneSmoothed = [&](FCompactPoseBoneIndex Bone, float MaxDeg, bool bShoulder)
			{
				const float PreviousYaw = bShoulder ? ShoulderAimYaw : UpperAimYaw;
				const float PreviousPitch = bShoulder ? ShoulderAimPitch : UpperAimPitch;
				const FVector2D Target = TargetYawPitch(MaxDeg, PreviousYaw);
				float Weight = 1.0f;
				if (ConverterAimDelta > 0.0f)
				{
					Weight = 1.0f - FMath::Exp(-ConverterAimDelta / AstrosolSuitAnim::ConverterAimSmoothSec);
				}
				else if (!bConverterAimLive)
				{
					Weight = 1.0f;
				}
				else
				{
					Weight = 0.0f;
				}
				float Yaw = AstrosolSuitAnim::LerpAngleRadians(PreviousYaw, Target.X, Weight);
				float Pitch = FMath::Lerp(PreviousPitch, Target.Y, Weight);
				const FVector Current = CurrentForward();
				const FVector HoldUp = Current.SizeSquared() >= 0.000001f ? CurrentHoldUp(Current) : FVector::UpVector;
				const FVector2D Limited = ClampYawPitch(Yaw, Pitch, Current, HoldUp, MaxDeg);
				Yaw = Limited.X;
				Pitch = Limited.Y;
				if (bShoulder)
				{
					ShoulderAimYaw = Yaw;
					ShoulderAimPitch = Pitch;
				}
				else
				{
					UpperAimYaw = Yaw;
					UpperAimPitch = Pitch;
				}
				ApplyYawThenPitch(Bone, Yaw, Pitch);
			};

			// hold_tool is already on the pose. Aim after that so the live muzzle
			// can follow the crosshair. Pose position and scale stay on the hold.
			AimBoneSmoothed(ShoulderCompact, AstrosolSuitAnim::ConverterShoulderAimDeg, true);
			AimBoneSmoothed(UpperCompact, AstrosolSuitAnim::ConverterUpperAimDeg, false);
			bConverterAimLive = true;
		}
	}

	return true;
}

void UAstrosolSuitAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	if (!HoldSequence)
	{
		HoldSequence = LoadObject<UAnimSequence>(
			nullptr,
			TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_hold_tool.A_Suit_hold_tool"));
		if (!HoldSequence)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSuit helmet rest"),
				TEXT("UAstrosolSuitAnimInstance::NativeInitializeAnimation"),
				TEXT("hold_tool failed to load, so the helmet rest pose cannot use the standing hold"));
		}
	}
}

void UAstrosolSuitAnimInstance::SetBodyClip(UAnimSequence* Sequence, float Time, bool bLooping)
{
	BodySequence = Sequence;
	BodyTime = Time;
	bBodyLooping = bLooping;
}

void UAstrosolSuitAnimInstance::SetHoldTool(bool bHold, UAnimSequence* InHoldSequence)
{
	bHoldTool = bHold;
	if (InHoldSequence)
	{
		HoldSequence = InHoldSequence;
	}
}

void UAstrosolSuitAnimInstance::SetVisorOverlay(UAnimSequence* Sequence, float Time, bool bActive, bool bBusy)
{
	VisorSequence = Sequence;
	VisorTime = Time;
	bVisorOverlay = bActive;
	bVisorBusy = bBusy;
}

void UAstrosolSuitAnimInstance::SetHelmetLook(float YawLagDeg, float PitchDeg, bool bInFallDamagePlaying)
{
	HelmetYawLagDeg = YawLagDeg;
	HelmetPitchDeg = PitchDeg;
	bFallDamagePlaying = bInFallDamagePlaying;
}

void UAstrosolSuitAnimInstance::SetConverterArmAim(bool bAim, const FVector& AimPoint, const FVector& MuzzleLocal, float DeltaTime)
{
	bConverterArmAim = bAim;
	bResetConverterAim = !bAim;
	ConverterAimPoint = AimPoint;
	ConverterMuzzleLocal = MuzzleLocal;
	ConverterAimDelta = DeltaTime;
}

void UAstrosolSuitAnimInstance::ResetConverterArmAim()
{
	bConverterArmAim = false;
	bResetConverterAim = true;
	ConverterAimDelta = 0.0f;
}

FAnimInstanceProxy* UAstrosolSuitAnimInstance::CreateAnimInstanceProxy()
{
	return new FAstrosolSuitAnimProxy(this);
}

void UAstrosolSuitAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}
