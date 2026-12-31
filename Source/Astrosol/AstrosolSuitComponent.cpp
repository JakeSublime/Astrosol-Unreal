#include "AstrosolSuitComponent.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolFlashlightComponent.h"
#include "AstrosolGameConfig.h"
#include "AstrosolFootprints.h"
#include "AstrosolHeldItems.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolMiningComponent.h"
#include "AstrosolSkyRig.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolWristDisplay.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace AstrosolSuit
{
	constexpr float HelmetLagSec = 0.05f;
	constexpr float HelmetLagMaxDeg = 12.0f;
	constexpr float CrackLightAt = 50.0f;
	constexpr float CrackHeavyBelow = 20.0f;
	constexpr int32 VisorSortPriority = 10;
	constexpr int32 LeakSortPriority = 9;

	constexpr float BlendSpaceEdge = 600.0f;
	constexpr float StrideEaseSec = 0.1f;
	constexpr float SprintBlendSec = 0.25f;
	constexpr float FootstepStrideMin = 0.3f;
	constexpr float AirBlend = 0.1f;
	constexpr float FallBlend = 0.08f;
	constexpr float RecoverBlend = 0.15f;
	constexpr float HoldBlend = 0.2f;
	constexpr float ArmBlend = 0.15f;
	// Short drops off small bumps should not flick into the float pose.
	constexpr float FloatDelay = 0.15f;
	constexpr float PodHandsDown = 0.45f;
	constexpr float AimEaseSec = 0.2f;
	constexpr float MinAimCm = 120.0f;
	constexpr float MaxAimCm = 1500.0f;

	const FName CameraSocket(TEXT("CameraSocket"));
	const FName HandSocket(TEXT("HandSocket_R"));

	// Same order as UAstrosolSuitComponent::EClip.
	const TCHAR* ClipNames[] = {
		TEXT("jump"), TEXT("float"), TEXT("land"), TEXT("fall_damage_light"), TEXT("fall_damage_heavy"), TEXT("pod_fall"),
		TEXT("hold_tool"), TEXT("hold_item"),
		TEXT("wrist_raise"), TEXT("wrist_hold"), TEXT("wrist_lower"),
		TEXT("visor_down"), TEXT("visor_up"),
	};

	template <typename T>
	T* LoadAsset(const TCHAR* Folder, const FString& Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Astrosol/Equipment/SuitV2/%s/%s.%s"), Folder, *Name, *Name);
		T* Asset = LoadObject<T>(nullptr, *Path);
		if (!Asset)
		{
			AstrosolLogFailure(TEXT("AstrosolSuit asset"), TEXT("UAstrosolSuitComponent"), FString::Printf(TEXT("Missing suit asset %s"), *Path));
		}
		return Asset;
	}

	bool ShowTorso()
	{
		return AstrosolGameConfig::GetInt(TEXT("suit_show_torso"), 1) != 0;
	}

	void SetShown(USceneComponent* Component, bool bShow)
	{
		if (Component)
		{
			Component->SetHiddenInGame(!bShow);
			Component->SetVisibility(bShow);
		}
	}

	float Approach(float Value, float Target, float DeltaTime, float Seconds)
	{
		return FMath::FInterpConstantTo(Value, Target, DeltaTime, 1.0f / FMath::Max(Seconds, 0.001f));
	}

	float Ease(float Alpha)
	{
		return FMath::SmoothStep(0.0f, 1.0f, Alpha);
	}

	float Advance(float Time, float DeltaTime, const UAnimSequence* Clip, bool bLoop)
	{
		const float Length = Clip ? Clip->GetPlayLength() : 0.0f;
		if (Length <= 0.0f)
		{
			return 0.0f;
		}
		return bLoop ? FMath::Fmod(Time + DeltaTime, Length) : FMath::Min(Time + DeltaTime, Length);
	}

	void CacheFootstepPhases(const UAnimSequence* Clip, float& OutLeft, float& OutRight, const TCHAR* ClipLabel)
	{
		OutLeft = 0.0f;
		OutRight = 0.5f;
		const float Length = Clip ? Clip->GetPlayLength() : 0.0f;
		bool bLeft = false;
		bool bRight = false;
		if (Clip && Length > 0.0f)
		{
			for (const FAnimSyncMarker& Marker : Clip->AuthoredSyncMarkers)
			{
				const float Phase = FMath::Frac(Marker.Time / Length);
				if (Marker.MarkerName == FName(TEXT("Footstep_L")))
				{
					OutLeft = Phase;
					bLeft = true;
				}
				else if (Marker.MarkerName == FName(TEXT("Footstep_R")))
				{
					OutRight = Phase;
					bRight = true;
				}
			}
		}
		if (!bLeft || !bRight)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSuit footstep markers"),
				TEXT("UAstrosolSuitComponent::LoadSuit"),
				FString::Printf(TEXT("%s is missing Footstep_L or Footstep_R, so footsteps use phases 0 and 0.5"), ClipLabel));
			if (!bLeft)
			{
				OutLeft = 0.0f;
			}
			if (!bRight)
			{
				OutRight = 0.5f;
			}
		}
	}

	bool CrossedMarker(float Prev, float Curr, float Marker)
	{
		Marker = FMath::Frac(Marker);
		if (Curr >= Prev)
		{
			return Marker > Prev && Marker <= Curr;
		}
		return Marker > Prev || Marker <= Curr;
	}
}

UAstrosolSuitComponent::UAstrosolSuitComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UAstrosolSuitComponent::BeginPlay()
{
	Super::BeginPlay();
	using AstrosolGameConfig::GetFloat;
	SunshadeDownAt = FMath::Clamp(GetFloat(TEXT("sun_glare_shade_down_at"), 0.5f), 0.0f, 1.0f);
	SunshadeUpAt = FMath::Clamp(GetFloat(TEXT("sun_glare_shade_up_at"), 0.5f), 0.0f, 1.0f);
	HeavyFallDamage = FMath::Max(GetFloat(TEXT("fall_heavy_damage"), 20.0f), 0.0f);
	JogRate = FMath::Clamp(GetFloat(TEXT("suit_jog_rate"), 1.3f), 0.25f, 8.0f);
	FullStrideSpeed = FMath::Max(GetFloat(TEXT("suit_full_stride_speed"), 4.0f), 0.5f) * 100.0f;
	StepLiftCm = FMath::Clamp(GetFloat(TEXT("step_lift_cm"), 8.0f), 0.0f, 50.0f);
	SprintStepLiftCm = FMath::Clamp(GetFloat(TEXT("sprint_step_lift_cm"), 12.0f), 0.0f, 50.0f);
	LoadSuit();
}

void UAstrosolSuitComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (WristDisplay)
	{
		WristDisplay->Shutdown();
	}
	Super::EndPlay(EndPlayReason);
}

AAstrosolCharacter* UAstrosolSuitComponent::Character() const
{
	return Cast<AAstrosolCharacter>(GetOwner());
}

UAnimSequence* UAstrosolSuitComponent::Clip(EClip Which) const
{
	const int32 Index = static_cast<int32>(Which);
	return Clips.IsValidIndex(Index) ? Clips[Index].Get() : nullptr;
}

float UAstrosolSuitComponent::Length(EClip Which) const
{
	const UAnimSequence* Sequence = Clip(Which);
	return Sequence ? Sequence->GetPlayLength() : 0.0f;
}

UAstrosolSuitAnimInstance* UAstrosolSuitComponent::Anim()
{
	UAstrosolSuitAnimInstance* Instance = BodyMesh ? Cast<UAstrosolSuitAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr;
	if (!Instance && BodyMesh)
	{
		BodyMesh->SetAnimInstanceClass(UAstrosolSuitAnimInstance::StaticClass());
		Instance = Cast<UAstrosolSuitAnimInstance>(BodyMesh->GetAnimInstance());
		if (!Instance && !bLoggedMissingAnim)
		{
			bLoggedMissingAnim = true;
			AstrosolLogFailure(TEXT("AstrosolSuit anim"), TEXT("UAstrosolSuitComponent::Anim"), TEXT("The suit animation instance is missing, so the suit cannot move"));
		}
	}
	return Instance;
}

USkeletalMeshComponent* UAstrosolSuitComponent::AddMesh(const TCHAR* Name, bool bLeader)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	USkeletalMesh* Asset = AstrosolSuit::LoadAsset<USkeletalMesh>(TEXT("Meshes"), FString::Printf(TEXT("SK_SuitV2_%s"), Name));
	if (!OwnerCharacter || !Asset)
	{
		return nullptr;
	}

	USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(OwnerCharacter, FName(FString::Printf(TEXT("Suit%s"), Name)));
	Mesh->SetSkeletalMesh(Asset);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->bEnableUpdateRateOptimizations = false;
	Mesh->SetCastShadow(true);
	Mesh->SetCastContactShadow(true);
	Mesh->SetReceivesDecals(false);
	// Meshes this close to the eye would otherwise hide terrain at the visor edge.
	Mesh->bUseAsOccluder = false;

	if (bLeader)
	{
		// The root sits on the ground and the mesh faces +Y, like the Unreal mannequin.
		const UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent();
		Mesh->SetupAttachment(OwnerCharacter->GetCapsuleComponent());
		Mesh->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -Capsule->GetUnscaledCapsuleHalfHeight()), FRotator(0.0, -90.0, 0.0));
		Mesh->SetAnimInstanceClass(UAstrosolSuitAnimInstance::StaticClass());
	}
	else
	{
		Mesh->SetupAttachment(BodyMesh);
		Mesh->SetLeaderPoseComponent(BodyMesh);
		Followers.Add(Mesh);
	}
	Mesh->RegisterComponent();
	return Mesh;
}

void UAstrosolSuitComponent::AddLeak()
{
	UStaticMesh* Asset = AstrosolSuit::LoadAsset<UStaticMesh>(TEXT("Effects"), TEXT("SM_SuitV2_OxygenLeak"));
	if (!Asset)
	{
		return;
	}
	if (!BodyMesh->DoesSocketExist(TEXT("LeakSocket")))
	{
		AstrosolLogFailure(TEXT("AstrosolSuit leak"), TEXT("UAstrosolSuitComponent::AddLeak"), TEXT("LeakSocket is missing, so the oxygen leak cannot show"));
		return;
	}
	LeakMesh = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("SuitOxygenLeak"));
	LeakMesh->SetStaticMesh(Asset);
	LeakMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LeakMesh->SetGenerateOverlapEvents(false);
	LeakMesh->SetCastShadow(false);
	LeakMesh->SetReceivesDecals(false);
	LeakMesh->bUseAsOccluder = false;
	LeakMesh->SetTranslucentSortPriority(AstrosolSuit::LeakSortPriority);
	LeakMesh->SetupAttachment(BodyMesh, TEXT("LeakSocket"));
	LeakMesh->RegisterComponent();
	AstrosolSuit::SetShown(LeakMesh, false);
}

void UAstrosolSuitComponent::LoadSuit()
{
	using namespace AstrosolSuit;
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		AstrosolLogFailure(TEXT("AstrosolSuit owner"), TEXT("UAstrosolSuitComponent::LoadSuit"), TEXT("The suit owner is not an Astrosol character"));
		return;
	}

	BodyMesh = AddMesh(TEXT("Body"), true);
	if (!BodyMesh)
	{
		return;
	}
	// The torso drives every other part. Hidden, it still casts a shadow.
	BodyMesh->SetCastHiddenShadow(true);
	SetShown(BodyMesh, ShowTorso());

	USkeletalMeshComponent* ArmL = nullptr;
	for (const TCHAR* Name : { TEXT("ArmL"), TEXT("ArmR"), TEXT("LegL"), TEXT("LegR") })
	{
		if (USkeletalMeshComponent* Limb = AddMesh(Name))
		{
			Limbs.Add(Limb);
			if (FCString::Strcmp(Name, TEXT("ArmL")) == 0)
			{
				ArmL = Limb;
			}
		}
	}
	if (USkeletalMeshComponent* Helmet = AddMesh(TEXT("Helmet")))
	{
		// Channel 1 carries the red interior light.
		Helmet->SetLightingChannels(true, true, false);
	}
	auto AddPane = [this](const TCHAR* Name) -> USkeletalMeshComponent*
	{
		USkeletalMeshComponent* Pane = AddMesh(Name);
		if (Pane)
		{
			Pane->SetTranslucentSortPriority(VisorSortPriority);
		}
		return Pane;
	};
	if (USkeletalMeshComponent* Glass = AddPane(TEXT("VisorGlass")))
	{
		VisorGlassMaterial = Glass->CreateDynamicMaterialInstance(0);
		if (VisorGlassMaterial)
		{
			VisorGlassMaterial->SetScalarParameterValue(TEXT("GlintAmount"), 0.0f);
		}
		else
		{
			AstrosolLogFailure(TEXT("AstrosolSuit visor glint"), TEXT("UAstrosolSuitComponent::LoadSuit"), TEXT("The visor material could not be created, so the sun glint stays off"));
		}
	}
	AddPane(TEXT("VisorShade"));
	CrackLightMesh = AddPane(TEXT("CrackLight"));
	CrackHeavyMesh = AddPane(TEXT("CrackHeavy"));
	AddLeak();

	static_assert(UE_ARRAY_COUNT(ClipNames) == static_cast<int32>(EClip::Count), "ClipNames must match EClip");
	for (const TCHAR* Name : ClipNames)
	{
		Clips.Add(LoadAsset<UAnimSequence>(TEXT("Animations"), FString::Printf(TEXT("A_SuitV2_%s"), Name)));
	}
	Locomotion = LoadAsset<UBlendSpace>(TEXT("Animations"), TEXT("BS_SuitV2_Locomotion"));
	WristLocomotion = LoadAsset<UBlendSpace>(TEXT("Animations"), TEXT("BS_SuitV2_WristLocomotion"));
	SprintClip = LoadAsset<UAnimSequence>(TEXT("Animations"), TEXT("A_SuitV2_sprint_forward"));
	WristSprintClip = LoadAsset<UAnimSequence>(TEXT("Animations"), TEXT("A_SuitV2_wrist_sprint_forward"));
	Pose.Locomotion = Locomotion;
	Pose.WristLocomotion = WristLocomotion;
	Pose.Sprint = SprintClip;
	Pose.WristSprint = WristSprintClip;
	UAnimSequence* JogClip = nullptr;
	if (Locomotion)
	{
		for (const FBlendSample& Sample : Locomotion->GetBlendSamples())
		{
			if (Sample.Animation && !Sample.SampleValue.IsNearlyZero() && Sample.Animation->GetPlayLength() > 0.0f)
			{
				StrideSeconds = Sample.Animation->GetPlayLength();
				JogClip = Sample.Animation;
				break;
			}
		}
	}
	CacheFootstepPhases(JogClip, JogFootL, JogFootR, TEXT("A_SuitV2 jog"));
	CacheFootstepPhases(SprintClip, SprintFootL, SprintFootR, TEXT("A_SuitV2_sprint_forward"));

	for (const TCHAR* Socket : { TEXT("CameraSocket"), TEXT("ToolSocket_R"), TEXT("FlashlightSocket") })
	{
		if (!BodyMesh->DoesSocketExist(Socket))
		{
			AstrosolLogFailure(TEXT("AstrosolSuit socket"), TEXT("UAstrosolSuitComponent::LoadSuit"), FString::Printf(TEXT("%s is missing from the suit"), Socket));
		}
	}

	WristDisplay = NewObject<UAstrosolWristDisplay>(this);
	if (!WristDisplay->Attach(ArmL, BodyMesh))
	{
		WristDisplay = nullptr;
	}

	if (UCameraComponent* Camera = OwnerCharacter->GetFirstPersonCamera())
	{
		Camera->bUsePawnControlRotation = false;
		Camera->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}

	bReady = true;
	SnapHelmetLag();

	// Measure where the palm sits in the hold pose, so items can be fitted in view axes.
	HeldItems = NewObject<UAstrosolHeldItems>(this);
	Pose.HoldClip = Clip(EClip::HoldItem);
	Pose.HoldWeight = 1.0f;
	ApplyPose();
	HeldItems->Build(BodyMesh, BodyMesh->GetSocketTransform(HandSocket).GetRelativeTransform(BodyMesh->GetSocketTransform(CameraSocket)));
	Pose.HoldClip = nullptr;
	Pose.HoldWeight = 0.0f;

	UpdateLook(0.0f);
	UpdateVisor(0.0f);
	UpdateIntegrityView();
	ApplyPose();
	FollowCamera();
	if (UAstrosolFlashlightComponent* Flashlight = OwnerCharacter->GetFlashlight())
	{
		Flashlight->AttachToHelmet();
	}
}

bool UAstrosolSuitComponent::GetSocketTransform(FName SocketName, FTransform& OutTransform) const
{
	if (BodyMesh && BodyMesh->DoesSocketExist(SocketName))
	{
		OutTransform = BodyMesh->GetSocketTransform(SocketName);
		return true;
	}
	return false;
}

FVector UAstrosolSuitComponent::GetEyeOffset() const
{
	const AActor* Owner = GetOwner();
	FTransform Socket;
	if (Owner && GetSocketTransform(AstrosolSuit::CameraSocket, Socket))
	{
		return Owner->GetActorTransform().InverseTransformPositionNoScale(Socket.GetLocation());
	}
	return FVector(0.0, 0.0, 64.0);
}

bool UAstrosolSuitComponent::CanHoldConverter() const
{
	return !bReady || (!bFalling && WantedItem == EAstrosolItemId::None);
}

void UAstrosolSuitComponent::SetLimbsHidden(bool bHidden)
{
	for (USkeletalMeshComponent* Limb : Limbs)
	{
		AstrosolSuit::SetShown(Limb, !bHidden);
	}
	if (BodyMesh)
	{
		// The torso would otherwise show or cast a standing shadow inside the cabin.
		AstrosolSuit::SetShown(BodyMesh, !bHidden && AstrosolSuit::ShowTorso());
		BodyMesh->SetCastShadow(!bHidden);
	}
}

void UAstrosolSuitComponent::SetRidingDropPod(bool bRiding)
{
	bRidingDropPod = bRiding;
	RideShake = FRotator::ZeroRotator;
	SetLimbsHidden(bRiding);
	if (bRiding && bReady)
	{
		bFalling = false;
		bWristHeld = false;
		Wrist = EWrist::Down;
		if (AAstrosolCharacter* RideOwner = Character())
		{
			RideOwner->SetWristCursor(false);
		}
		Pose.WristWeight = 0.0f;
		Pose.LookWeight = 1.0f;
		Pose.Move = FVector2D::ZeroVector;
		HoldAlpha = 0.0f;
		PlayBody(EClip::Count, false, 0.0f);
		SnapHelmetLag();
		UpdateHold(0.0f);
		UpdateLook(0.0f);
		ApplyPose();
		FollowCamera();
	}
}

void UAstrosolSuitComponent::PlayBody(EClip Which, bool bLoop, float Blend)
{
	if (Which != EClip::Count && !Clip(Which))
	{
		Which = EClip::Count;
	}
	// Keep the pose that dominates when a blend is cut short.
	if (BlendAlpha >= 0.5f)
	{
		Pose.PreviousBody = Pose.Body;
		bPreviousLoops = bBodyLoops;
	}
	BodyClip = Which;
	bBodyLoops = bLoop;
	Pose.Body.Clip = Clip(Which);
	Pose.Body.Time = 0.0f;
	BlendSeconds = Blend;
	BlendAlpha = Blend > 0.0f ? 0.0f : 1.0f;
	Pose.BodyBlend = BlendAlpha;
}

void UAstrosolSuitComponent::NotifyJump()
{
	if (bReady && !bFalling)
	{
		AirSeconds = 0.0f;
		PlayBody(EClip::Jump, false, AstrosolSuit::AirBlend);
	}
}

void UAstrosolSuitComponent::NotifyLand(float FallDamage)
{
	if (!bReady || bFalling)
	{
		return;
	}
	const bool bWasAirborne = BodyClip == EClip::Jump || BodyClip == EClip::Float;
	AirSeconds = 0.0f;
	if (FallDamage > 0.0f)
	{
		StartFall(FallDamage >= HeavyFallDamage ? EClip::FallHeavy : EClip::FallLight);
	}
	else if (bWasAirborne)
	{
		PlayBody(EClip::Land, false, AstrosolSuit::AirBlend);
	}
	PlaceFootprints(false, false, true);
}

void UAstrosolSuitComponent::StartPodFall(float SecondsToGround)
{
	if (!bReady)
	{
		return;
	}
	if (bRidingDropPod)
	{
		SetRidingDropPod(false);
	}
	if (bFalling && BodyClip == EClip::PodFall)
	{
		FallRate = 1.0f;
		return;
	}
	StartFall(EClip::PodFall);
	PodScreenOn = PodScreenOff = -1.0f;
	if (const UAnimSequence* Fall = Clip(EClip::PodFall))
	{
		for (const FAnimSyncMarker& Marker : Fall->AuthoredSyncMarkers)
		{
			if (Marker.MarkerName == FName(TEXT("WristScreenOn")))
			{
				PodScreenOn = Marker.Time;
			}
			else if (Marker.MarkerName == FName(TEXT("WristScreenOff")))
			{
				PodScreenOff = Marker.Time;
			}
		}
		if (PodScreenOn < 0.0f || PodScreenOff <= PodScreenOn)
		{
			AstrosolLogFailure(TEXT("AstrosolSuit pod fall markers"), TEXT("UAstrosolSuitComponent::StartPodFall"),
				TEXT("pod_fall is missing WristScreenOn or WristScreenOff, so the wrist screen stays dark during the fall"));
		}
	}
	// Stretch the opening so the hands meet the ground as the carry ends.
	FallRate = FMath::Clamp(AstrosolSuit::PodHandsDown / FMath::Max(SecondsToGround, 0.05f), 0.25f, 3.0f);
}

void UAstrosolSuitComponent::StartFall(EClip Which)
{
	if (!Clip(Which))
	{
		return;
	}
	bFalling = true;
	FallRate = 1.0f;
	FallSeconds = 0.0f;
	PlayBody(Which, false, AstrosolSuit::FallBlend);
	Pose.Move = FVector2D::ZeroVector;
	Wrist = EWrist::Down;
	if (bVisorQueued)
	{
		bVisorQueued = false;
		StartVisor();
	}
	if (bVisorBusy)
	{
		FinishVisor();
	}
	if (AAstrosolCharacter* OwnerCharacter = Character())
	{
		OwnerCharacter->SetWristCursor(false);
		if (UAstrosolMiningComponent* Mining = OwnerCharacter->GetMining())
		{
			Mining->StopMiningInput();
		}
	}
}

void UAstrosolSuitComponent::EndFall()
{
	bFalling = false;
	if (AAstrosolCharacter* OwnerCharacter = Character())
	{
		if (AController* Controller = OwnerCharacter->GetController())
		{
			// Every fall clip ends looking level along the body.
			Controller->SetControlRotation(FRotator(0.0, OwnerCharacter->GetActorRotation().Yaw, 0.0));
		}
	}
	SnapHelmetLag();
	PlayBody(EClip::Count, false, AstrosolSuit::RecoverBlend);
}

void UAstrosolSuitComponent::UpdateStride(float DeltaTime)
{
	using namespace AstrosolSuit;
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UCharacterMovementComponent* Move = OwnerCharacter->GetCharacterMovement();
	FVector2D Target = FVector2D::ZeroVector;
	if (!bFalling && !bRidingDropPod && Move && Move->IsMovingOnGround())
	{
		const FVector Local = OwnerCharacter->GetActorTransform().InverseTransformVectorNoScale(OwnerCharacter->GetVelocity());
		const FVector2D Flat(Local.Y, Local.X);
		const double Speed = Flat.Size();
		if (Speed > 10.0)
		{
			// The jog clips sit on a diamond, so diagonals reach its edge.
			const FVector2D Diamond = Flat / (FMath::Abs(Flat.X) + FMath::Abs(Flat.Y));
			Target = Diamond * (BlendSpaceEdge * FMath::Min(Speed / FullStrideSpeed, 1.0));
		}
	}
	else if (!bFalling && !bRidingDropPod && BodyClip == EClip::Count)
	{
		Target = Pose.Move;
	}
	Pose.Move = FMath::Lerp(Pose.Move, Target, static_cast<double>(1.0f - FMath::Exp(-DeltaTime / StrideEaseSec)));

	const float Stride = FMath::Clamp(static_cast<float>(FMath::Abs(Pose.Move.X) + FMath::Abs(Pose.Move.Y)) / BlendSpaceEdge, 0.0f, 1.0f);
	const float Rate = FMath::Lerp(0.8f, JogRate, Stride);

	const bool bOnGround = Move && Move->IsMovingOnGround();
	const bool bBriefAir = !bFalling && !bRidingDropPod && BodyClip == EClip::Count && Move && Move->IsFalling();
	if (!bBriefAir)
	{
		const float Wanted = (bOnGround && !bFalling && !bRidingDropPod && OwnerCharacter && OwnerCharacter->IsSprinting()) ? 1.0f : 0.0f;
		SprintWeight = Approach(SprintWeight, Wanted, DeltaTime, SprintBlendSec);
	}
	Pose.SprintWeight = SprintWeight;
	Pose.Sprint = SprintClip;
	Pose.WristSprint = WristSprintClip;

	const float SprintSeconds = (SprintClip && SprintClip->GetPlayLength() > 0.0f) ? SprintClip->GetPlayLength() : 1.5f;
	const float CycleSeconds = FMath::Max(FMath::Lerp(StrideSeconds, SprintSeconds, SprintWeight), 0.01f);
	const float PrevPhase = Pose.StridePhase;
	Pose.StridePhase = FMath::Frac(Pose.StridePhase + DeltaTime * Rate / CycleSeconds);
	Pose.IdleTime = FMath::Fmod(Pose.IdleTime + DeltaTime, 1200.0f);
	Pose.WristHoldTime = FMath::Fmod(Pose.WristHoldTime + DeltaTime, 1200.0f);

	// Lift the whole suit between footsteps, so the helmet and arms stay put around the camera.
	const bool bStepping = bOnGround && !bFalling && !bRidingDropPod && BodyClip == EClip::Count;
	StepLiftWeight = Approach(StepLiftWeight, bStepping ? Stride : 0.0f, DeltaTime, 0.2f);
	// Matches the authored hop: each foot is down for the first 30 percent of its step.
	constexpr float Contact = 0.3f;
	const float StepU = FMath::Frac(FMath::Frac(Pose.StridePhase - JogFootL + 1.0f) * 2.0f);
	const float Flight = FMath::Clamp((StepU - Contact) / (1.0f - Contact), 0.0f, 1.0f);
	const float Lift = 4.0f * Flight * (1.0f - Flight) * StepLiftWeight * FMath::Lerp(StepLiftCm, SprintStepLiftCm, SprintWeight);
	if (BodyMesh && Lift != StepLiftNow)
	{
		StepLiftNow = Lift;
		BodyMesh->SetRelativeLocation(FVector(0.0, 0.0, Lift - OwnerCharacter->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	}

	const bool bCanStep = bOnGround && !bFalling && !bRidingDropPod && BodyClip == EClip::Count && Stride > FootstepStrideMin;
	if (bCanStep)
	{
		const bool bSprintMarks = SprintWeight >= 0.5f;
		const float Left = bSprintMarks ? SprintFootL : JogFootL;
		const float Right = bSprintMarks ? SprintFootR : JogFootR;
		const bool bLeft = CrossedMarker(PrevPhase, Pose.StridePhase, Left);
		const bool bRight = CrossedMarker(PrevPhase, Pose.StridePhase, Right);
		if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
		{
			if (bLeft)
			{
				Board->PlayFootstep(true);
			}
			if (bRight)
			{
				Board->PlayFootstep(false);
			}
		}
		PlaceFootprints(bLeft, bRight, false);
	}
}

void UAstrosolSuitComponent::UpdateBody(float DeltaTime)
{
	using namespace AstrosolSuit;
	if (bRidingDropPod)
	{
		return;
	}
	UpdateStride(DeltaTime);

	const float Step = bFalling ? DeltaTime * FallRate : DeltaTime;
	Pose.Body.Time = Advance(Pose.Body.Time, Step, Pose.Body.Clip, bBodyLoops);
	Pose.PreviousBody.Time = Advance(Pose.PreviousBody.Time, DeltaTime, Pose.PreviousBody.Clip, bPreviousLoops);
	BlendAlpha = Approach(BlendAlpha, 1.0f, DeltaTime, BlendSeconds);
	Pose.BodyBlend = Ease(BlendAlpha);

	const bool bDone = Pose.Body.Clip && !bBodyLoops && Pose.Body.Time >= Pose.Body.Clip->GetPlayLength();
	if (bFalling)
	{
		FallSeconds += DeltaTime;
		Pose.LookWeight = 1.0f - Ease(FMath::Clamp(FallSeconds / 0.15f, 0.0f, 1.0f));
		if (bDone)
		{
			EndFall();
		}
		return;
	}
	Pose.LookWeight = 1.0f;

	const UCharacterMovementComponent* Move = Character()->GetCharacterMovement();
	const bool bAirborne = Move && Move->IsFalling();
	AirSeconds = bAirborne ? AirSeconds + DeltaTime : 0.0f;

	if (BodyClip == EClip::Jump)
	{
		if (bDone)
		{
			PlayBody(EClip::Float, true, 0.0f);
		}
	}
	else if (BodyClip == EClip::Float)
	{
		if (!bAirborne)
		{
			PlayBody(EClip::Count, false, RecoverBlend);
		}
	}
	else if (AirSeconds > FloatDelay)
	{
		PlayBody(EClip::Float, true, 0.2f);
	}
	else if (BodyClip == EClip::Land)
	{
		// Walking on cuts the recovery short once the dip has passed.
		const bool bWalkingOn = Pose.Body.Time > 0.2f && Pose.Move.SizeSquared() > FMath::Square(150.0);
		if (bDone || bWalkingOn)
		{
			PlayBody(EClip::Count, false, bDone ? RecoverBlend : 0.25f);
		}
	}
}

void UAstrosolSuitComponent::UpdateHold(float DeltaTime)
{
	using namespace AstrosolSuit;
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter->GetInventory();
	const EAstrosolItemId Selected = Inventory ? Inventory->GetSelectedHotbarItem() : EAstrosolItemId::None;
	WantedItem = HeldItems && HeldItems->Has(Selected) ? Selected : EAstrosolItemId::None;

	const UAnimSequence* Wanted = nullptr;
	if (!bFalling && !bRidingDropPod && !OwnerCharacter->IsInDropPod())
	{
		if (WantedItem != EAstrosolItemId::None)
		{
			Wanted = Clip(EClip::HoldItem);
		}
		else if (Inventory && Inventory->HasConverterEquipped())
		{
			Wanted = Clip(EClip::HoldTool);
		}
	}

	const bool bSwap = Wanted && (Wanted != Pose.HoldClip || WantedItem != HeldItem);
	if (bSwap && (HoldAlpha <= 0.0f || !Pose.HoldClip))
	{
		Pose.HoldClip = Wanted;
		HeldItem = WantedItem;
		HoldAlpha = Approach(HoldAlpha, 1.0f, DeltaTime, HoldBlend);
	}
	else if (bSwap || !Wanted)
	{
		HoldAlpha = Approach(HoldAlpha, 0.0f, DeltaTime, bFalling ? FallBlend : HoldBlend * 0.6f);
	}
	else
	{
		HoldAlpha = Approach(HoldAlpha, 1.0f, DeltaTime, HoldBlend);
	}
	Pose.HoldWeight = Ease(HoldAlpha);
	if (HeldItems)
	{
		HeldItems->Show(HoldAlpha > 0.25f && !bFalling ? HeldItem : EAstrosolItemId::None);
	}

	// Aim along the view at an eased distance, so turning never drags the arm behind.
	const bool bAim = bAimValid && Pose.HoldClip && Pose.HoldClip == Clip(EClip::HoldTool);
	Pose.AimWeight = Approach(Pose.AimWeight, bAim ? 1.0f : 0.0f, DeltaTime, HoldBlend);
	const FVector Eye = BodyMesh->GetSocketTransform(CameraSocket, RTS_Component).GetLocation();
	Pose.AimTarget = Eye + FRotator(LivePitch(), 90.0f, 0.0f).Vector() * AimDistance;
}

void UAstrosolSuitComponent::ApplyConverterArmAim(float DeltaTime, const FVector& AimPoint, bool bInAimValid)
{
	bAimValid = bInAimValid;
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	if (bAimValid && Camera)
	{
		const float Distance = FMath::Clamp(static_cast<float>(FVector::Dist(Camera->GetComponentLocation(), AimPoint)), AstrosolSuit::MinAimCm, AstrosolSuit::MaxAimCm);
		AimDistance = FMath::Lerp(AimDistance, Distance, 1.0f - FMath::Exp(-DeltaTime / AstrosolSuit::AimEaseSec));
	}
}

void UAstrosolSuitComponent::SetWristHeld(bool bHeld)
{
	bWristHeld = bHeld;
}

void UAstrosolSuitComponent::ClickWrist()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!WristDisplay || !OwnerCharacter || Wrist != EWrist::Up)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(OwnerCharacter->GetController());
	WristDisplay->HandleClick(PC, OwnerCharacter->GetSurvival());
}

void UAstrosolSuitComponent::StepWristPage(int32 Step)
{
	if (IsWristRaised())
	{
		WristDisplay->StepPage(Step);
	}
}

bool UAstrosolSuitComponent::ProjectWristScreen(APlayerController* PC, FVector2D& OutViewport) const
{
	return WristDisplay && WristDisplay->ProjectCenterToViewport(PC, OutViewport);
}

void UAstrosolSuitComponent::RefreshWrist()
{
	if (WristDisplay && Character())
	{
		WristDisplay->Refresh(Character()->GetSurvival());
	}
}

void UAstrosolSuitComponent::UpdateWrist(float DeltaTime)
{
	using namespace AstrosolSuit;
	const AAstrosolCharacter* OwnerCharacter = Character();
	if (OwnerCharacter->IsInventoryOpen() || OwnerCharacter->IsCheatMenuOpen())
	{
		// The release can go to the menu, so let go here.
		bWristHeld = false;
	}
	const bool bWant = bWristHeld && !bFalling && !bRidingDropPod && !bVisorBusy && !bVisorQueued
		&& !OwnerCharacter->IsInDropPod() && Clip(EClip::WristRaise) && Clip(EClip::WristHold) && Clip(EClip::WristLower);
	const float RaiseLength = FMath::Max(Length(EClip::WristRaise), 0.01f);
	const float LowerLength = FMath::Max(Length(EClip::WristLower), 0.01f);

	switch (Wrist)
	{
	case EWrist::Down:
		if (bWant)
		{
			Wrist = EWrist::Raising;
			WristTime = 0.0f;
		}
		break;
	case EWrist::Raising:
		if (!bWant)
		{
			Wrist = EWrist::Lowering;
			WristTime = (1.0f - WristTime / RaiseLength) * LowerLength;
		}
		else if ((WristTime += DeltaTime) >= RaiseLength)
		{
			Wrist = EWrist::Up;
			WristTime = 0.0f;
			Pose.WristHoldTime = 0.0f;
		}
		break;
	case EWrist::Up:
		WristTime = Advance(WristTime, DeltaTime, Clip(EClip::WristHold), true);
		if (!bWant)
		{
			Wrist = EWrist::Lowering;
			WristTime = 0.0f;
		}
		break;
	case EWrist::Lowering:
		if (bWant)
		{
			Wrist = EWrist::Raising;
			WristTime = (1.0f - WristTime / LowerLength) * RaiseLength;
		}
		else if ((WristTime += DeltaTime * (bVisorQueued ? 1.5f : 1.0f)) >= LowerLength)
		{
			Wrist = EWrist::Down;
		}
		break;
	}

	if (Wrist != EWrist::Down)
	{
		const EClip Which = Wrist == EWrist::Raising ? EClip::WristRaise : (Wrist == EWrist::Up ? EClip::WristHold : EClip::WristLower);
		Pose.WristClip = Clip(Which);
		Pose.WristTime = WristTime;
	}
	const bool bUp = Wrist != EWrist::Down;
	Pose.WristWeight = Approach(Pose.WristWeight, bUp ? 1.0f : 0.0f, DeltaTime, bFalling ? FallBlend : ArmBlend);
	const bool bGrounded = BodyClip == EClip::Count;
	if (Wrist == EWrist::Up)
	{
		Pose.WristMoveWeight = Approach(Pose.WristMoveWeight, bGrounded ? 1.0f : 0.0f, DeltaTime, ArmBlend);
	}
	else
	{
		Pose.WristMoveWeight = Approach(Pose.WristMoveWeight, 0.0f, DeltaTime, ArmBlend);
	}

	if (AAstrosolCharacter* MutableOwner = Character())
	{
		MutableOwner->SetWristRaised(IsWristRaised());
	}
	if (WristDisplay)
	{
		const bool bPodCheck = bFalling && BodyClip == EClip::PodFall && Pose.Body.Time >= PodScreenOn && Pose.Body.Time < PodScreenOff;
		WristDisplay->SetShown(bUp || bPodCheck, OwnerCharacter->GetSurvival());
		if (Wrist == EWrist::Up && OwnerCharacter->IsWristCursorActive())
		{
			// Hover has to follow the mouse and the swaying arm this frame.
			APlayerController* PC = Cast<APlayerController>(OwnerCharacter->GetController());
			WristDisplay->UpdateHover(PC);
		}
		else
		{
			WristDisplay->ClearHover();
		}
		WristDisplay->Advance(DeltaTime);
	}
}

float UAstrosolSuitComponent::GetSunshadeCut() const
{
	if (bVisorBusy)
	{
		const float Total = Length(bVisorDown ? EClip::VisorDown : EClip::VisorUp);
		const float Progress = Total > 0.0f ? FMath::Clamp(VisorTime / Total, 0.0f, 1.0f) : 1.0f;
		if (bVisorDown)
		{
			return Progress >= SunshadeDownAt ? 1.0f : 0.0f;
		}
		return Progress < SunshadeUpAt ? 1.0f : 0.0f;
	}
	return bVisorDown ? 1.0f : 0.0f;
}

void UAstrosolSuitComponent::TryToggleVisor()
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	if (!bReady || IsVisorBusy() || bFalling || !OwnerCharacter || OwnerCharacter->IsInventoryOpen() || OwnerCharacter->IsCheatMenuOpen())
	{
		return;
	}
	if (Wrist != EWrist::Down)
	{
		// The same hand does both, so the wrist comes down first.
		bVisorQueued = true;
		return;
	}
	StartVisor();
}

void UAstrosolSuitComponent::StartVisor()
{
	bVisorDown = !bVisorDown;
	VisorTime = 0.0f;
	bVisorBusy = true;
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->PlaySunshade(bVisorDown);
	}
	if (Length(bVisorDown ? EClip::VisorDown : EClip::VisorUp) <= 0.0f)
	{
		AstrosolLogFailure(TEXT("AstrosolSuit visor"), TEXT("UAstrosolSuitComponent::StartVisor"), TEXT("The visor clip is missing, so the sunshade switches at once"));
		FinishVisor();
	}
}

void UAstrosolSuitComponent::FinishVisor()
{
	bVisorBusy = false;
	VisorTime = Length(bVisorDown ? EClip::VisorDown : EClip::VisorUp);
}

void UAstrosolSuitComponent::UpdateVisor(float DeltaTime)
{
	if (bVisorQueued && Wrist == EWrist::Down)
	{
		bVisorQueued = false;
		StartVisor();
	}
	const EClip Which = bVisorDown ? EClip::VisorDown : EClip::VisorUp;
	if (bVisorBusy)
	{
		VisorTime += DeltaTime;
		if (VisorTime >= Length(Which))
		{
			FinishVisor();
		}
	}
	else
	{
		// Parked, only the shade keeps the clip's last frame.
		VisorTime = Length(Which);
	}
	Pose.VisorClip = Clip(Which);
	Pose.VisorTime = VisorTime;
	const bool bReach = bVisorBusy && !bRidingDropPod && !Character()->IsInDropPod() && VisorTime < Length(Which) - AstrosolSuit::ArmBlend;
	Pose.VisorWeight = AstrosolSuit::Approach(Pose.VisorWeight, bReach ? 1.0f : 0.0f, DeltaTime, AstrosolSuit::ArmBlend);
}

void UAstrosolSuitComponent::UpdateLeakLoopFromSurvival()
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->SetGasLeakLoop(Survival && Survival->GetSuitIntegrity() < AstrosolSuit::CrackHeavyBelow);
	}
}

void UAstrosolSuitComponent::UpdateIntegrityView()
{
	using namespace AstrosolSuit;
	const UAstrosolSurvivalComponent* Survival = Character()->GetSurvival();
	const float Integrity = Survival ? Survival->GetSuitIntegrity() : CrackLightAt;
	const int32 Level = Integrity < CrackHeavyBelow ? 2 : (Integrity <= CrackLightAt ? 1 : 0);
	if (Level == CrackLevel)
	{
		return;
	}
	CrackLevel = Level;
	// Helmet hide wins over the crack and leak view.
	ApplyHelmetVisibility();
}

void UAstrosolSuitComponent::ApplyHelmetVisibility()
{
	using namespace AstrosolSuit;
	const bool bShowHelmet = !bHelmetHidden;
	for (USkeletalMeshComponent* Follower : Followers)
	{
		if (!Follower)
		{
			continue;
		}
		const FString Name = Follower->GetName();
		if (Name == TEXT("SuitHelmet") || Name == TEXT("SuitVisorGlass") || Name == TEXT("SuitVisorShade"))
		{
			SetShown(Follower, bShowHelmet);
		}
	}
	SetShown(CrackLightMesh, bShowHelmet && CrackLevel == 1);
	SetShown(CrackHeavyMesh, bShowHelmet && CrackLevel == 2);
	SetShown(LeakMesh, bShowHelmet && CrackLevel == 2);
}

void UAstrosolSuitComponent::SetHelmetHidden(bool bHidden)
{
	bHelmetHidden = bHidden;
	ApplyHelmetVisibility();
}

bool UAstrosolSuitComponent::FootLocation(bool bLeft, FVector& OutLocation) const
{
	if (!BodyMesh)
	{
		return false;
	}
	const FName Ball = bLeft ? FName(TEXT("ball_l")) : FName(TEXT("ball_r"));
	const FName Foot = bLeft ? FName(TEXT("foot_l")) : FName(TEXT("foot_r"));
	if (BodyMesh->GetBoneIndex(Ball) != INDEX_NONE)
	{
		OutLocation = BodyMesh->GetBoneLocation(Ball);
		return true;
	}
	if (BodyMesh->GetBoneIndex(Foot) != INDEX_NONE)
	{
		OutLocation = BodyMesh->GetBoneLocation(Foot);
		return true;
	}
	return false;
}

void UAstrosolSuitComponent::PlaceFootprints(bool bLeft, bool bRight, bool bBoth)
{
	if (!bLeft && !bRight && !bBoth)
	{
		return;
	}
	UAstrosolFootprintSubsystem* Prints = UAstrosolFootprintSubsystem::Get(this);
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!Prints || !OwnerCharacter)
	{
		return;
	}

	auto PlaceOne = [this, Prints, OwnerCharacter](bool bIsLeft)
	{
		FVector Location;
		if (!FootLocation(bIsLeft, Location))
		{
			if (!bLoggedMissingFootBone)
			{
				bLoggedMissingFootBone = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit footprint bones"),
					TEXT("UAstrosolSuitComponent::PlaceFootprints"),
					TEXT("ball_l/ball_r and foot_l/foot_r are missing, so boot prints cannot be placed"));
			}
			return;
		}
		Prints->PlaceStep(OwnerCharacter, Location, bIsLeft);
	};

	if (bBoth || bLeft)
	{
		PlaceOne(true);
	}
	if (bBoth || bRight)
	{
		PlaceOne(false);
	}
}

float UAstrosolSuitComponent::LivePitch() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	return OwnerCharacter && OwnerCharacter->GetController()
		? static_cast<float>(FMath::ClampAngle(OwnerCharacter->GetControlRotation().Pitch, -85.0, 85.0))
		: 0.0f;
}

void UAstrosolSuitComponent::SnapHelmetLag()
{
	if (const AActor* Owner = GetOwner())
	{
		HelmetYaw = Owner->GetActorRotation().Yaw;
		HelmetPitch = LivePitch();
	}
}

void UAstrosolSuitComponent::UpdateLook(float DeltaTime)
{
	using namespace AstrosolSuit;
	const float Yaw = Character()->GetActorRotation().Yaw;
	const float Pitch = LivePitch();
	const float Weight = 1.0f - FMath::Exp(-DeltaTime / HelmetLagSec);
	const float Lag = FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw, HelmetYaw) * (1.0f - Weight), -HelmetLagMaxDeg, HelmetLagMaxDeg);
	HelmetYaw = Yaw + Lag;
	HelmetPitch = FMath::Clamp(FMath::Lerp(HelmetPitch, Pitch, Weight), Pitch - HelmetLagMaxDeg, Pitch + HelmetLagMaxDeg);
	if (!bFalling)
	{
		Pose.LookPitch = Pitch;
		Pose.HelmetPitch = HelmetPitch;
		Pose.HelmetYaw = Lag;
	}
}

void UAstrosolSuitComponent::ApplyPose()
{
	UAstrosolSuitAnimInstance* Instance = Anim();
	if (!Instance)
	{
		return;
	}
	Instance->State = Pose;
	// Mesh animation normally runs before this tick, so pose again for this frame.
	BodyMesh->TickAnimation(0.0f, false);
	BodyMesh->RefreshBoneTransforms();
	for (USkeletalMeshComponent* Follower : Followers)
	{
		if (Follower)
		{
			Follower->UpdateFollowerComponent();
		}
	}
}

void UAstrosolSuitComponent::FollowCamera()
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	if (!Camera)
	{
		return;
	}
	FRotator Look = OwnerCharacter->GetControlRotation();
	Look.Pitch = LivePitch();
	Look.Roll = 0.0f;

	FTransform Socket;
	if (!GetSocketTransform(AstrosolSuit::CameraSocket, Socket))
	{
		Camera->SetWorldLocationAndRotation(OwnerCharacter->GetActorLocation() + FVector(0.0, 0.0, 64.0), Look);
		return;
	}
	FQuat Rotation = Look.Quaternion();
	if (bFalling)
	{
		// Keep the clip's roll. The clips stay inside 80 degrees of pitch.
		Rotation = FQuat::Slerp(Socket.GetRotation(), Rotation, Pose.LookWeight).GetNormalized();
	}
	else if (bRidingDropPod)
	{
		Rotation = Rotation * RideShake.Quaternion();
	}
	Camera->SetWorldLocationAndRotation(Socket.GetLocation(), Rotation);
}

void UAstrosolSuitComponent::UpdateVisorSunGlint()
{
	if (!VisorGlassMaterial)
	{
		return;
	}
	if (!Sky.IsValid())
	{
		for (TActorIterator<AAstrosolSkyRig> It(GetWorld()); It; ++It)
		{
			Sky = *It;
			break;
		}
	}
	const AAstrosolSkyRig* Rig = Sky.Get();
	const FVector Sun = Rig ? Rig->GetSunDirection().GetSafeNormal() : FVector::ZeroVector;
	if (Sun.IsNearlyZero())
	{
		VisorGlassMaterial->SetScalarParameterValue(TEXT("GlintAmount"), 0.0f);
		if (!bLoggedMissingSky)
		{
			bLoggedMissingSky = true;
			AstrosolLogFailure(TEXT("AstrosolSuit visor glint"), TEXT("UAstrosolSuitComponent::UpdateVisorSunGlint"), TEXT("The sky rig or sun direction is missing, so the visor sun glint stays off"));
		}
		return;
	}
	const UCameraComponent* Camera = Character()->GetFirstPersonCamera();
	const bool bFacing = Camera && FVector::DotProduct(Camera->GetForwardVector(), Sun) > 0.0;
	const float Glint = bFacing ? Rig->GetSunLampFraction() * Rig->GetSunCoverFactor() * Rig->GetSunVisibleFraction() : 0.0f;
	VisorGlassMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(Sun.X, Sun.Y, Sun.Z, 0.0f));
	VisorGlassMaterial->SetScalarParameterValue(TEXT("GlintAmount"), Glint);
}

void UAstrosolSuitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bReady)
	{
		return;
	}
	UpdateBody(DeltaTime);
	UpdateLook(DeltaTime);
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		const AAstrosolCharacter* OwnerCharacter = Character();
		Board->TrackHeadTurn(OwnerCharacter->GetControlRotation(), DeltaTime,
			!bFalling && !OwnerCharacter->IsInventoryOpen() && !OwnerCharacter->IsCheatMenuOpen() && !OwnerCharacter->IsWristCursorActive());
	}
	UpdateWrist(DeltaTime);
	UpdateVisor(DeltaTime);
	UpdateHold(DeltaTime);
	UpdateIntegrityView();
	ApplyPose();
	FollowCamera();
	UpdateVisorSunGlint();
}
