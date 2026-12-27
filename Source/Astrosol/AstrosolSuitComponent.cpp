#include "AstrosolSuitComponent.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolFlashlightComponent.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolMiningComponent.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSuitAnimInstance.h"
#include "AstrosolSurvivalComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"

namespace AstrosolSuit
{
	constexpr float HelmetLagSec = 0.05f;
	constexpr float HelmetLagMaxDeg = 12.0f;
	constexpr float CrackLightAt = 50.0f;
	constexpr float CrackHeavyBelow = 20.0f;
	constexpr int32 VisorSortPriority = 10;
	constexpr float MoveEps = 20.0f;
	const FName CameraSocket(TEXT("CameraSocket"));
	const FName ToolSocket(TEXT("ToolSocket_R"));
	const FName HandSocket(TEXT("HandSocket_R"));

	const TCHAR* VisibleMeshes[] = {
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/SuitArmL.SuitArmL"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/SuitArmR.SuitArmR"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/SuitLegL.SuitLegL"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/SuitLegR.SuitLegR"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/HelmetRing.HelmetRing"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/HelmetFloor.HelmetFloor"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/VisorGlass.VisorGlass"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/VisorShade.VisorShade"),
	};
	const TCHAR* VisibleNames[] = {
		TEXT("SuitArmL"), TEXT("SuitArmR"), TEXT("SuitLegL"), TEXT("SuitLegR"),
		TEXT("HelmetRing"), TEXT("HelmetFloor"), TEXT("VisorGlass"), TEXT("VisorShade"),
	};
	const TCHAR* LeakMeshPaths[] = {
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakCore.LeakCore"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakFace0.LeakFace0"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakFace1.LeakFace1"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakFace2.LeakFace2"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakFace3.LeakFace3"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakJet.LeakJet"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakMist.LeakMist"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakPulse0.LeakPulse0"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakPulse1.LeakPulse1"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakPulse2.LeakPulse2"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakPulse3.LeakPulse3"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakPulse4.LeakPulse4"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakWisp0.LeakWisp0"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakWisp1.LeakWisp1"),
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/LeakWisp2.LeakWisp2"),
	};

	void StopActingAsOccluder(USkeletalMeshComponent* Mesh, const TCHAR* ComponentName)
	{
		if (!Mesh)
		{
			return;
		}

		// Mesh components default to occluders. Close helmet and visor meshes
		// would otherwise hide terrain at the visor edge during a lagged turn.
		Mesh->bUseAsOccluder = false;
		Mesh->MarkRenderStateDirty();
		if (Mesh->bUseAsOccluder)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSuit visor occlusion"),
				TEXT("UAstrosolSuitComponent::AddSuitMesh"),
				FString::Printf(
					TEXT("%s still acts as an occluder, so terrain at the visor edge can pop"),
					ComponentName ? ComponentName : TEXT("worn mesh")));
		}
	}

	bool ReadHelmetLivePitch(const AAstrosolCharacter* OwnerCharacter, float& OutPitch)
	{
		static bool bLoggedMissingHelmetPitch = false;
		const APlayerController* PC = OwnerCharacter
			? Cast<APlayerController>(OwnerCharacter->GetController())
			: nullptr;
		if (!PC)
		{
			if (!bLoggedMissingHelmetPitch)
			{
				bLoggedMissingHelmetPitch = true;
				AstrosolLogFailure(
					TEXT("AstrosolSuit helmet pitch"),
					TEXT("UAstrosolSuitComponent"),
					TEXT("Control pitch cannot be read, so helmet lag cannot follow signed look pitch"));
			}
			return false;
		}

		// Same signed look pitch FollowCamera uses. Raw control pitch can wrap
		// a slight downward look to about 359, which would snap the helmet.
		const FRotator Control = OwnerCharacter->GetControlRotation();
		OutPitch = FMath::ClampAngle(Control.Pitch, -85.0f, 85.0f);
		return true;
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
	LoadSuit();
}

AAstrosolCharacter* UAstrosolSuitComponent::Character() const
{
	return Cast<AAstrosolCharacter>(GetOwner());
}

void UAstrosolSuitComponent::LogMissing(const TCHAR* Key, const FString& Why)
{
	AstrosolLogFailure(Key, TEXT("UAstrosolSuitComponent"), Why);
}

USkeletalMeshComponent* UAstrosolSuitComponent::AddSuitMesh(
	const TCHAR* MeshPath,
	const TCHAR* ComponentName,
	bool bHideFromCamera,
	bool bLeader)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return nullptr;
	}

	USkeletalMesh* MeshAsset = LoadObject<USkeletalMesh>(nullptr, MeshPath);
	if (!MeshAsset)
	{
		LogMissing(
			TEXT("AstrosolSuit mesh"),
			FString::Printf(TEXT("Missing suit mesh %s"), MeshPath));
		return nullptr;
	}

	USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(OwnerCharacter, ComponentName);
	if (!Mesh)
	{
		LogMissing(
			TEXT("AstrosolSuit mesh"),
			FString::Printf(TEXT("Failed to create suit mesh component %s"), ComponentName));
		return nullptr;
	}

	Mesh->SetSkeletalMesh(MeshAsset);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->bEnableUpdateRateOptimizations = false;
	ConfigureShadows(Mesh, bHideFromCamera);
	AstrosolSuit::StopActingAsOccluder(Mesh, ComponentName);

	if (bLeader)
	{
		Mesh->SetupAttachment(OwnerCharacter->GetCapsuleComponent());
		// The imported rig origin is the pelvis, the same as the old Godot player.
		// CameraSocket rest is the eye near Z=65. Dropping the mesh by capsule
		// half-height sinks the helmet into the torso and the camera looks inward.
		Mesh->SetRelativeLocation(FVector::ZeroVector);
		Mesh->SetRelativeRotation(FRotator::ZeroRotator);
		Mesh->SetRelativeScale3D(FVector::OneVector);
		Mesh->SetAnimInstanceClass(UAstrosolSuitAnimInstance::StaticClass());
	}
	else if (BodyMesh)
	{
		Mesh->SetupAttachment(BodyMesh);
		Mesh->SetLeaderPoseComponent(BodyMesh);
	}
	else
	{
		Mesh->SetupAttachment(OwnerCharacter->GetCapsuleComponent());
	}

	Mesh->RegisterComponent();
	AstrosolSuit::StopActingAsOccluder(Mesh, ComponentName);
	if (bHideFromCamera)
	{
		Mesh->SetHiddenInGame(true);
		Mesh->SetVisibility(false);
		Mesh->SetOwnerNoSee(true);
		Mesh->SetCastHiddenShadow(true);
	}
	else
	{
		Mesh->SetHiddenInGame(false);
		Mesh->SetVisibility(true);
	}

	if (FCString::Strcmp(ComponentName, TEXT("HelmetRing")) == 0
		|| FCString::Strcmp(ComponentName, TEXT("HelmetFloor")) == 0)
	{
		Mesh->SetLightingChannels(true, true, false);
	}

	WornMeshes.Add(Mesh);
	return Mesh;
}

void UAstrosolSuitComponent::ConfigureShadows(USkeletalMeshComponent* Mesh, bool bHiddenFromCamera)
{
	if (!Mesh)
	{
		return;
	}

	Mesh->SetCastShadow(true);
	Mesh->SetCastHiddenShadow(bHiddenFromCamera);
	Mesh->bCastDynamicShadow = true;
	Mesh->bCastStaticShadow = true;
	Mesh->SetCastContactShadow(true);
}

void UAstrosolSuitComponent::ApplyVisorSeeThrough()
{
	USkeletalMeshComponent* VisorGlass = FindWornMesh(TEXT("VisorGlass"));
	if (!VisorGlass)
	{
		LogMissing(TEXT("AstrosolSuit VisorGlass clear"), TEXT("VisorGlass is missing, so the interior view cannot stay clear glass"));
		return;
	}

	UMaterialInterface* VisorMat = LoadObject<UMaterialInterface>(
		nullptr,
		TEXT("/Game/Astrosol/Equipment/Suit/Materials/MI_VisorGlass.MI_VisorGlass"));
	if (!VisorMat)
	{
		LogMissing(TEXT("AstrosolSuit VisorGlass clear"), TEXT("MI_VisorGlass is missing, so the visor cannot stay clear glass from inside"));
		return;
	}

	VisorGlass->SetMaterial(0, VisorMat);
	VisorGlass->SetTranslucentSortPriority(AstrosolSuit::VisorSortPriority);

	if (USkeletalMeshComponent* VisorShade = FindWornMesh(TEXT("VisorShade")))
	{
		UMaterialInterface* ShadeMat = LoadObject<UMaterialInterface>(
			nullptr,
			TEXT("/Game/Astrosol/Equipment/Suit/Materials/MI_VisorShade.MI_VisorShade"));
		if (!ShadeMat)
		{
			LogMissing(TEXT("AstrosolSuit VisorShade cut"), TEXT("MI_VisorShade is missing, so the sunshade cannot cut the view"));
		}
		else
		{
			VisorShade->SetMaterial(0, ShadeMat);
		}
		VisorShade->SetTranslucentSortPriority(AstrosolSuit::VisorSortPriority);
	}
}

void UAstrosolSuitComponent::ApplyCrackSeeThrough(
	USkeletalMeshComponent* Mesh,
	const TCHAR* MaterialPath,
	const TCHAR* CrackName)
{
	if (!Mesh)
	{
		return;
	}

	UMaterialInterface* CrackMat = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (!CrackMat)
	{
		LogMissing(
			TEXT("AstrosolSuit crack glass"),
			FString::Printf(TEXT("%s material is missing at %s, so the crack pane cannot stay clear from inside"), CrackName, MaterialPath));
		return;
	}

	Mesh->SetMaterial(0, CrackMat);
	Mesh->SetTranslucentSortPriority(AstrosolSuit::VisorSortPriority);
}

void UAstrosolSuitComponent::ApplyHelmetFloorTwoSided()
{
	USkeletalMeshComponent* HelmetFloor = FindWornMesh(TEXT("HelmetFloor"));
	if (!HelmetFloor)
	{
		LogMissing(TEXT("AstrosolSuit HelmetFloor two-sided"), TEXT("HelmetFloor is missing, so the neck seal cannot draw both sides"));
		return;
	}

	UMaterialInterface* Source = HelmetFloor->GetMaterial(0);
	if (!Source)
	{
		LogMissing(TEXT("AstrosolSuit HelmetFloor two-sided"), TEXT("HelmetFloor has no material to draw both sides"));
		return;
	}

	UMaterialInstanceDynamic* FloorMat = UMaterialInstanceDynamic::Create(Source, HelmetFloor);
	if (!FloorMat)
	{
		LogMissing(TEXT("AstrosolSuit HelmetFloor two-sided"), TEXT("Failed to create a two-sided HelmetFloor material"));
		return;
	}

	FloorMat->BasePropertyOverrides.bOverride_TwoSided = true;
	FloorMat->BasePropertyOverrides.TwoSided = true;
	FloorMat->InitStaticPermutation();
	HelmetFloor->SetMaterial(0, FloorMat);
}

UAnimSequence* UAstrosolSuitComponent::LoadClip(const TCHAR* Path, const TCHAR* ClipName)
{
	UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path);
	if (!Clip)
	{
		LogMissing(
			TEXT("AstrosolSuit clip"),
			FString::Printf(TEXT("Missing suit clip %s at %s"), ClipName, Path));
	}
	return Clip;
}

void UAstrosolSuitComponent::LoadSuit()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		LogMissing(TEXT("AstrosolSuit owner"), TEXT("Suit component owner is not an Astrosol character"));
		return;
	}

	BodyMesh = AddSuitMesh(
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/SuitBody.SuitBody"),
		TEXT("SuitBody"),
		true,
		true);
	if (!BodyMesh)
	{
		return;
	}

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(AstrosolSuit::VisibleMeshes); ++Index)
	{
		USkeletalMeshComponent* Mesh = AddSuitMesh(
			AstrosolSuit::VisibleMeshes[Index],
			AstrosolSuit::VisibleNames[Index],
			false,
			false);
		if (Mesh && FCString::Strcmp(AstrosolSuit::VisibleNames[Index], TEXT("VisorShade")) == 0)
		{
			VisorShadeMesh = Mesh;
			Mesh->SetHiddenInGame(false);
			Mesh->SetVisibility(true);
		}
	}

	ApplyVisorSeeThrough();

	CrackLightMesh = AddSuitMesh(
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/CrackLight.CrackLight"),
		TEXT("CrackLight"),
		false,
		false);
	CrackHeavyMesh = AddSuitMesh(
		TEXT("/Game/Astrosol/Equipment/Suit/Meshes/CrackHeavy.CrackHeavy"),
		TEXT("CrackHeavy"),
		false,
		false);
	if (CrackLightMesh)
	{
		CrackLightMesh->SetHiddenInGame(true);
		CrackLightMesh->SetVisibility(false);
	}
	if (CrackHeavyMesh)
	{
		CrackHeavyMesh->SetHiddenInGame(true);
		CrackHeavyMesh->SetVisibility(false);
	}
	ApplyCrackSeeThrough(
		CrackLightMesh,
		TEXT("/Game/Astrosol/Equipment/Suit/Materials/MI_CrackLight.MI_CrackLight"),
		TEXT("CrackLight"));
	ApplyCrackSeeThrough(
		CrackHeavyMesh,
		TEXT("/Game/Astrosol/Equipment/Suit/Materials/MI_CrackHeavy.MI_CrackHeavy"),
		TEXT("CrackHeavy"));
	ApplyHelmetFloorTwoSided();

	const TCHAR* ExpectedWornNames[] = {
		TEXT("SuitBody"),
		TEXT("SuitArmL"), TEXT("SuitArmR"), TEXT("SuitLegL"), TEXT("SuitLegR"),
		TEXT("HelmetRing"), TEXT("HelmetFloor"), TEXT("VisorGlass"), TEXT("VisorShade"),
		TEXT("CrackLight"), TEXT("CrackHeavy"),
	};
	for (const TCHAR* ExpectedName : ExpectedWornNames)
	{
		if (!FindWornMesh(ExpectedName))
		{
			LogMissing(
				TEXT("AstrosolSuit visor occlusion"),
				FString::Printf(
					TEXT("Worn mesh %s is missing, so that mesh cannot stop occluding terrain at the visor edge"),
					ExpectedName));
		}
	}

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(AstrosolSuit::LeakMeshPaths); ++Index)
	{
		const FString Name = FString::Printf(TEXT("SuitLeak%d"), Index);
		USkeletalMeshComponent* Leak = AddSuitMesh(AstrosolSuit::LeakMeshPaths[Index], *Name, false, false);
		if (Leak)
		{
			Leak->SetHiddenInGame(true);
			Leak->SetVisibility(false);
			LeakMeshes.Add(Leak);
		}
		else
		{
			LogMissing(
				TEXT("AstrosolSuit visor occlusion"),
				FString::Printf(
					TEXT("Leak mesh %s is missing, so that mesh cannot stop occluding terrain at the visor edge"),
					*Name));
		}
	}

	for (USkeletalMeshComponent* Worn : WornMeshes)
	{
		if (Worn && Worn->bUseAsOccluder)
		{
			LogMissing(
				TEXT("AstrosolSuit visor occlusion"),
				FString::Printf(
					TEXT("%s still acts as an occluder after suit load, so terrain at the visor edge can pop"),
					*Worn->GetName()));
		}
	}

	JumpClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_jump.A_Suit_jump"), TEXT("jump"));
	FloatClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_float.A_Suit_float"), TEXT("float"));
	LandClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_land.A_Suit_land"), TEXT("land"));
	FallDamageClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_fall_damage.A_Suit_fall_damage"), TEXT("fall_damage"));
	JogForwardClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_jog_forward.A_Suit_jog_forward"), TEXT("jog_forward"));
	JogBackClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_jog_back.A_Suit_jog_back"), TEXT("jog_back"));
	HoldToolClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_hold_tool.A_Suit_hold_tool"), TEXT("hold_tool"));
	VisorDownClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_visor_down.A_Suit_visor_down"), TEXT("visor_down"));
	VisorUpClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_visor_up.A_Suit_visor_up"), TEXT("visor_up"));
	OxygenLeakClip = LoadClip(TEXT("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_oxygen_leak.A_Suit_oxygen_leak"), TEXT("oxygen_leak"));

	FTransform SocketXform;
	if (!GetSocketTransform(AstrosolSuit::CameraSocket, SocketXform))
	{
		LogMissing(TEXT("AstrosolSuit CameraSocket"), TEXT("CameraSocket is missing, so the visor camera cannot sit at the helmet eye"));
	}
	if (!GetSocketTransform(AstrosolSuit::ToolSocket, SocketXform))
	{
		LogMissing(TEXT("AstrosolSuit ToolSocket_R"), TEXT("ToolSocket_R is missing, so the held converter cannot sit on the right hand"));
	}
	if (!GetSocketTransform(AstrosolSuit::HandSocket, SocketXform))
	{
		LogMissing(TEXT("AstrosolSuit HandSocket_R"), TEXT("HandSocket_R is missing"));
	}
	if (BodyMesh->GetBoneIndex(TEXT("Neck")) == INDEX_NONE)
	{
		LogMissing(TEXT("AstrosolSuit Neck"), TEXT("Neck bone is missing, so the helmet cannot nod with look"));
	}
	if (BodyMesh->GetBoneIndex(TEXT("Head")) == INDEX_NONE)
	{
		LogMissing(TEXT("AstrosolSuit Head"), TEXT("Head bone is missing"));
	}
	if (BodyMesh->GetBoneIndex(TEXT("Visor")) == INDEX_NONE)
	{
		LogMissing(TEXT("AstrosolSuit Visor"), TEXT("Visor bone is missing, so the sunshade cannot park"));
	}
	if (BodyMesh->GetBoneIndex(TEXT("Shoulder_R")) == INDEX_NONE
		&& BodyMesh->GetBoneIndex(TEXT("Shoulder.R")) == INDEX_NONE)
	{
		LogMissing(
			TEXT("AstrosolSuit Shoulder_R"),
			TEXT("Shoulder_R bone is missing, so the converter cannot aim at the crosshair"));
	}
	if (BodyMesh->GetBoneIndex(TEXT("UpperArm_R")) == INDEX_NONE
		&& BodyMesh->GetBoneIndex(TEXT("UpperArm.R")) == INDEX_NONE)
	{
		LogMissing(
			TEXT("AstrosolSuit UpperArm_R"),
			TEXT("UpperArm_R bone is missing, so the converter cannot aim at the crosshair"));
	}

	if (UCameraComponent* Camera = OwnerCharacter->GetFirstPersonCamera())
	{
		Camera->bUsePawnControlRotation = false;
		Camera->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}

	PlayBodyClip(HoldToolClip ? HoldToolClip : JogForwardClip, true);
	SnapHelmetLag();
	bReady = BodyMesh != nullptr;
	UpdateIntegrityView();
	MountHelmetLamp();
}

bool UAstrosolSuitComponent::GetSocketTransform(FName SocketName, FTransform& OutTransform) const
{
	if (BodyMesh && BodyMesh->DoesSocketExist(SocketName))
	{
		OutTransform = BodyMesh->GetSocketTransform(SocketName);
		return true;
	}

	for (USkeletalMeshComponent* Mesh : WornMeshes)
	{
		if (Mesh && Mesh->DoesSocketExist(SocketName))
		{
			OutTransform = Mesh->GetSocketTransform(SocketName);
			return true;
		}
	}
	return false;
}

USkeletalMeshComponent* UAstrosolSuitComponent::FindSocketMesh(FName SocketName) const
{
	if (BodyMesh && BodyMesh->DoesSocketExist(SocketName))
	{
		return BodyMesh;
	}
	for (USkeletalMeshComponent* Mesh : WornMeshes)
	{
		if (Mesh && Mesh->DoesSocketExist(SocketName))
		{
			return Mesh;
		}
	}
	return BodyMesh;
}

void UAstrosolSuitComponent::NotifyJump()
{
	bJumpLatched = true;
	bLandLatched = false;
}

void UAstrosolSuitComponent::NotifyLand(bool bFallDamage)
{
	bLandLatched = true;
	bLandFallDamage = bFallDamage;
	bJumpLatched = false;
	if (bFallDamage)
	{
		bHardLandLookPending = true;
		if (!FallDamageClip)
		{
			LogMissing(TEXT("AstrosolSuit fall_damage"), TEXT("fall_damage clip is missing, so a hard land cannot play the recovery pose"));
		}
	}
}

bool UAstrosolSuitComponent::IsFallDamagePlaying() const
{
	if (bLandLatched && bLandFallDamage)
	{
		return true;
	}
	return CurrentBodyClip == FallDamageClip && FallDamageClip && !ClipFinished();
}

void UAstrosolSuitComponent::TryToggleVisor()
{
	if (!bReady || bVisorBusy)
	{
		return;
	}

	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter || OwnerCharacter->IsInventoryOpen() || OwnerCharacter->IsCheatMenuOpen())
	{
		return;
	}

	if (UAstrosolMiningComponent* Mining = OwnerCharacter->GetMining())
	{
		Mining->StopMiningInput();
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolSuit visor mining"),
			TEXT("UAstrosolSuitComponent::TryToggleVisor"),
			TEXT("Mining component is missing, so the converter cannot be stopped for the visor clip"));
	}

	bVisorBusy = true;
	VisorTime = 0.0f;
	bVisorDown = !bVisorDown;
	if (VisorShadeMesh)
	{
		VisorShadeMesh->SetHiddenInGame(false);
		VisorShadeMesh->SetVisibility(true);
	}
}

void UAstrosolSuitComponent::UpdateLeakLoopFromSurvival()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	const bool bShouldLeak = Survival && Survival->GetSuitIntegrity() < AstrosolSuit::CrackHeavyBelow;
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->SetGasLeakLoop(bShouldLeak);
	}
}

void UAstrosolSuitComponent::SnapHelmetLag()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return;
	}

	HelmetYaw = OwnerCharacter->GetActorRotation().Yaw;
	float LivePitch = HelmetPitch;
	if (AstrosolSuit::ReadHelmetLivePitch(OwnerCharacter, LivePitch))
	{
		HelmetPitch = LivePitch;
	}
	bHelmetLagReady = true;
}

void UAstrosolSuitComponent::AdoptHardLandLook()
{
	if (!bHardLandLookPending || IsFallDamagePlaying())
	{
		return;
	}

	AAstrosolCharacter* OwnerCharacter = Character();
	APlayerController* PC = OwnerCharacter ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
	FTransform SocketXform;
	if (PC && GetSocketTransform(AstrosolSuit::CameraSocket, SocketXform))
	{
		FRotator Look = SocketToUnrealCameraRotation(SocketXform);
		Look.Pitch = FMath::ClampAngle(Look.Pitch, -85.0f, 85.0f);
		Look.Roll = 0.0f;
		PC->SetControlRotation(Look);
	}
	SnapHelmetLag();
	bHardLandLookPending = false;
}

float UAstrosolSuitComponent::ClipLength(UAnimSequence* Clip) const
{
	return Clip ? Clip->GetPlayLength() : 0.0f;
}

bool UAstrosolSuitComponent::ClipFinished() const
{
	const float Length = ClipLength(CurrentBodyClip);
	if (Length <= 0.0f)
	{
		return true;
	}
	return BodyTime >= Length - 0.02f;
}

void UAstrosolSuitComponent::PlayBodyClip(UAnimSequence* Clip, bool bLoop)
{
	if (CurrentBodyClip == Clip && bCurrentBodyLoop == bLoop)
	{
		return;
	}
	CurrentBodyClip = Clip;
	bCurrentBodyLoop = bLoop;
	BodyTime = 0.0f;
}

void UAstrosolSuitComponent::AdvanceClipTime(float DeltaTime)
{
	if (!CurrentBodyClip)
	{
		return;
	}

	BodyTime += DeltaTime;
	const float Length = ClipLength(CurrentBodyClip);
	if (Length <= 0.0f)
	{
		return;
	}
	if (bCurrentBodyLoop)
	{
		BodyTime = FMath::Fmod(BodyTime, Length);
	}
	else if (BodyTime > Length)
	{
		BodyTime = Length;
	}
}

void UAstrosolSuitComponent::UpdateLocomotion(float DeltaTime)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return;
	}

	if (CurrentBodyClip == JumpClip && JumpClip && !ClipFinished())
	{
		AdvanceClipTime(DeltaTime);
		return;
	}
	if (CurrentBodyClip == LandClip && LandClip && !ClipFinished())
	{
		AdvanceClipTime(DeltaTime);
		return;
	}
	if (CurrentBodyClip == FallDamageClip && FallDamageClip && !ClipFinished())
	{
		AdvanceClipTime(DeltaTime);
		return;
	}

	if (bJumpLatched)
	{
		bJumpLatched = false;
		PlayBodyClip(JumpClip, false);
		AdvanceClipTime(DeltaTime);
		return;
	}
	if (bLandLatched)
	{
		bLandLatched = false;
		PlayBodyClip(bLandFallDamage ? FallDamageClip : LandClip, false);
		AdvanceClipTime(DeltaTime);
		return;
	}

	const UCharacterMovementComponent* Move = OwnerCharacter->GetCharacterMovement();
	const bool bOnFloor = Move && Move->IsMovingOnGround();
	if (!bOnFloor)
	{
		PlayBodyClip(FloatClip, true);
		AdvanceClipTime(DeltaTime);
		return;
	}

	const FVector LocalVel = OwnerCharacter->GetActorTransform().InverseTransformVectorNoScale(OwnerCharacter->GetVelocity());
	const float Horizontal = FVector(LocalVel.X, LocalVel.Y, 0.0f).Size();
	if (Horizontal <= AstrosolSuit::MoveEps)
	{
		PlayBodyClip(HoldToolClip, true);
		AdvanceClipTime(DeltaTime);
		return;
	}
	if (LocalVel.X < -AstrosolSuit::MoveEps && FMath::Abs(LocalVel.X) >= FMath::Abs(LocalVel.Y))
	{
		PlayBodyClip(JogBackClip, true);
		AdvanceClipTime(DeltaTime);
		return;
	}
	PlayBodyClip(JogForwardClip, true);
	AdvanceClipTime(DeltaTime);
}

void UAstrosolSuitComponent::UpdateVisor(float DeltaTime)
{
	if (VisorShadeMesh)
	{
		VisorShadeMesh->SetHiddenInGame(false);
		VisorShadeMesh->SetVisibility(true);
	}

	if (!bVisorBusy)
	{
		return;
	}

	UAnimSequence* Clip = bVisorDown ? VisorDownClip : VisorUpClip;
	const float Length = ClipLength(Clip);
	VisorTime += DeltaTime;
	if (Length <= 0.0f)
	{
		LogMissing(TEXT("AstrosolSuit visor length"), TEXT("Visor clip length is missing, so H stays locked"));
		return;
	}
	if (VisorTime >= Length)
	{
		bVisorBusy = false;
		VisorTime = Length;
	}
}

void UAstrosolSuitComponent::UpdateIntegrityView()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	const float Integrity = Survival ? Survival->GetSuitIntegrity() : AstrosolSuit::CrackLightAt;

	const bool bLight = Integrity <= AstrosolSuit::CrackLightAt && Integrity >= AstrosolSuit::CrackHeavyBelow;
	const bool bHeavy = Integrity < AstrosolSuit::CrackHeavyBelow;
	if (CrackLightMesh)
	{
		CrackLightMesh->SetHiddenInGame(!bLight);
		CrackLightMesh->SetVisibility(bLight);
	}
	if (CrackHeavyMesh)
	{
		CrackHeavyMesh->SetHiddenInGame(!bHeavy);
		CrackHeavyMesh->SetVisibility(bHeavy);
	}

	if (bHeavy != bLeakActive)
	{
		bLeakActive = bHeavy;
		SetLeakMeshesPlaying(bHeavy);
	}
}

void UAstrosolSuitComponent::SetLeakMeshesPlaying(bool bPlaying)
{
	for (USkeletalMeshComponent* Leak : LeakMeshes)
	{
		if (!Leak)
		{
			continue;
		}
		Leak->SetHiddenInGame(!bPlaying);
		Leak->SetVisibility(bPlaying);
		if (bPlaying && OxygenLeakClip)
		{
			Leak->SetLeaderPoseComponent(nullptr);
			Leak->PlayAnimation(OxygenLeakClip, true);
		}
		else if (BodyMesh)
		{
			Leak->SetLeaderPoseComponent(BodyMesh);
		}
	}
}

void UAstrosolSuitComponent::UpdateHelmetLag(float DeltaTime)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return;
	}

	const float LiveYaw = OwnerCharacter->GetActorRotation().Yaw;
	float LivePitch = HelmetPitch;
	AstrosolSuit::ReadHelmetLivePitch(OwnerCharacter, LivePitch);

	if (!bHelmetLagReady)
	{
		SnapHelmetLag();
		return;
	}

	if (DeltaTime > 0.0f)
	{
		const float Weight = 1.0f - FMath::Exp(-DeltaTime / AstrosolSuit::HelmetLagSec);
		HelmetYaw += FMath::FindDeltaAngleDegrees(HelmetYaw, LiveYaw) * Weight;
		HelmetPitch = FMath::Lerp(HelmetPitch, LivePitch, Weight);
	}

	const float YawOff = FMath::FindDeltaAngleDegrees(LiveYaw, HelmetYaw);
	HelmetYaw = LiveYaw + FMath::Clamp(YawOff, -AstrosolSuit::HelmetLagMaxDeg, AstrosolSuit::HelmetLagMaxDeg);
	HelmetPitch = FMath::Clamp(HelmetPitch, LivePitch - AstrosolSuit::HelmetLagMaxDeg, LivePitch + AstrosolSuit::HelmetLagMaxDeg);
}

USkeletalMeshComponent* UAstrosolSuitComponent::FindWornMesh(const TCHAR* ComponentName) const
{
	for (USkeletalMeshComponent* Mesh : WornMeshes)
	{
		if (Mesh && Mesh->GetName() == ComponentName)
		{
			return Mesh;
		}
	}
	return nullptr;
}

FRotator UAstrosolSuitComponent::SocketToUnrealCameraRotation(const FTransform& SocketXform)
{
	// CameraSocket rest looks along Unreal camera +X. Build the camera rotator
	// from that socket +X and +Z so a converted Godot -Z socket still looks out.
	const FVector Forward = SocketXform.GetUnitAxis(EAxis::X);
	const FVector Up = SocketXform.GetUnitAxis(EAxis::Z);
	if (Forward.IsNearlyZero() || Up.IsNearlyZero())
	{
		return SocketXform.Rotator();
	}
	return FRotationMatrix::MakeFromXZ(Forward, Up).Rotator();
}

void UAstrosolSuitComponent::LogFirstCameraFollow(const FTransform& SocketXform, const UCameraComponent* Camera)
{
	if (bLoggedFirstCameraFollow)
	{
		return;
	}
	bLoggedFirstCameraFollow = true;

	const FVector Scale = BodyMesh ? BodyMesh->GetComponentScale() : FVector::ZeroVector;
	const FVector Facing = BodyMesh ? BodyMesh->GetForwardVector() : FVector::ZeroVector;
	const FVector SocketLoc = SocketXform.GetLocation();
	const FVector CameraLoc = Camera ? Camera->GetComponentLocation() : FVector::ZeroVector;
	const FRotator CameraRot = Camera ? Camera->GetComponentRotation() : FRotator::ZeroRotator;
	const FVector LookFwd = Camera ? Camera->GetForwardVector() : FVector::ZeroVector;
	AstrosolLogFailure(
		TEXT("AstrosolSuit visor camera first follow"),
		TEXT("UAstrosolSuitComponent::FollowCamera"),
		FString::Printf(
			TEXT("scale=(%.2f,%.2f,%.2f) facing=(%.2f,%.2f,%.2f) socket=(%.1f,%.1f,%.1f) camera=(%.1f,%.1f,%.1f) rot=(P=%.1f,Y=%.1f,R=%.1f) look=(%.2f,%.2f,%.2f)"),
			Scale.X, Scale.Y, Scale.Z,
			Facing.X, Facing.Y, Facing.Z,
			SocketLoc.X, SocketLoc.Y, SocketLoc.Z,
			CameraLoc.X, CameraLoc.Y, CameraLoc.Z,
			CameraRot.Pitch, CameraRot.Yaw, CameraRot.Roll,
			LookFwd.X, LookFwd.Y, LookFwd.Z));

	if (BodyMesh && FVector::DotProduct(LookFwd, Facing) < 0.5f)
	{
		LogMissing(
			TEXT("AstrosolSuit visor camera look"),
			FString::Printf(
				TEXT("Camera look (%.2f,%.2f,%.2f) is not facing the suit visor (%.2f,%.2f,%.2f)"),
				LookFwd.X, LookFwd.Y, LookFwd.Z,
				Facing.X, Facing.Y, Facing.Z));
	}

	USkeletalMeshComponent* SuitBody = FindWornMesh(TEXT("SuitBody"));
	if (!SuitBody || !SuitBody->bHiddenInGame || SuitBody->IsVisible())
	{
		LogMissing(TEXT("AstrosolSuit SuitBody hide"), TEXT("SuitBody is missing or still drawn, so the camera can see the inside of the torso"));
	}

	USkeletalMeshComponent* CrackLight = FindWornMesh(TEXT("CrackLight"));
	if (CrackLight && CrackLight->IsVisible())
	{
		UMaterialInterface* CrackMat = CrackLight->GetMaterial(0);
		const UMaterial* CrackBase = CrackMat ? CrackMat->GetMaterial() : nullptr;
		if (!CrackBase || CrackBase->GetBlendMode() == BLEND_Opaque)
		{
			LogMissing(
				TEXT("AstrosolSuit CrackLight opaque"),
				TEXT("CrackLight is showing with an opaque material, so the visor stays blocked from inside"));
		}
	}

	USkeletalMeshComponent* HelmetFloor = FindWornMesh(TEXT("HelmetFloor"));
	USkeletalMeshComponent* VisorGlass = FindWornMesh(TEXT("VisorGlass"));
	if (!HelmetFloor || HelmetFloor->bHiddenInGame)
	{
		LogMissing(TEXT("AstrosolSuit HelmetFloor view"), TEXT("HelmetFloor is missing or hidden, so the neck seal cannot be seen from inside"));
	}
	if (!VisorGlass || VisorGlass->bHiddenInGame)
	{
		LogMissing(TEXT("AstrosolSuit VisorGlass view"), TEXT("VisorGlass is missing or hidden, so the visor cannot be seen from inside"));
	}

	if (USkeletalMeshComponent* HelmetRing = FindWornMesh(TEXT("HelmetRing")))
	{
		if (USkeletalMesh* RingAsset = HelmetRing->GetSkeletalMeshAsset())
		{
			const FBoxSphereBounds RingBounds = RingAsset->GetBounds();
			const FBox RingBox = FBox(RingBounds.Origin - RingBounds.BoxExtent, RingBounds.Origin + RingBounds.BoxExtent).ExpandBy(8.0f);
			const FVector LocalSocket = BodyMesh
				? BodyMesh->GetComponentTransform().InverseTransformPosition(SocketLoc)
				: SocketLoc;
			if (!RingBox.IsInsideOrOn(LocalSocket))
			{
				LogMissing(
					TEXT("AstrosolSuit CameraSocket helmet"),
					FString::Printf(
						TEXT("CameraSocket local (%.1f,%.1f,%.1f) sits outside HelmetRing bounds"),
						LocalSocket.X, LocalSocket.Y, LocalSocket.Z));
			}
		}
	}
}

void UAstrosolSuitComponent::FollowCamera()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	if (!Camera)
	{
		return;
	}

	FRotator LiveLook = OwnerCharacter->GetControlRotation();
	LiveLook.Pitch = FMath::ClampAngle(LiveLook.Pitch, -85.0f, 85.0f);
	LiveLook.Roll = 0.0f;

	FTransform SocketXform;
	if (!GetSocketTransform(AstrosolSuit::CameraSocket, SocketXform))
	{
		if (!bLoggedMissingFollowSocket)
		{
			bLoggedMissingFollowSocket = true;
			LogMissing(TEXT("AstrosolSuit CameraSocket follow"), TEXT("CameraSocket is missing, so the visor camera stays on the pawn eye instead of world space"));
		}
		Camera->SetWorldLocation(OwnerCharacter->GetActorLocation() + FVector(0.0f, 0.0f, 64.0f));
		Camera->SetWorldRotation(LiveLook);
		return;
	}

	const FVector Eye = SocketXform.GetLocation();
	if (IsFallDamagePlaying())
	{
		FRotator SocketLook = SocketToUnrealCameraRotation(SocketXform);
		SocketLook.Roll = 0.0f;
		Camera->SetWorldLocation(Eye);
		Camera->SetWorldRotation(SocketLook);
		LogFirstCameraFollow(SocketXform, Camera);
		return;
	}

	Camera->SetWorldLocation(Eye);
	Camera->SetWorldRotation(LiveLook);
	LogFirstCameraFollow(SocketXform, Camera);
}

void UAstrosolSuitComponent::MountHelmetLamp()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return;
	}
	if (UAstrosolFlashlightComponent* Flashlight = OwnerCharacter->GetFlashlight())
	{
		Flashlight->AttachToHelmet();
	}
}

void UAstrosolSuitComponent::ApplyAnimState()
{
	if (!BodyMesh)
	{
		return;
	}

	UAstrosolSuitAnimInstance* Anim = Cast<UAstrosolSuitAnimInstance>(BodyMesh->GetAnimInstance());
	if (!Anim)
	{
		BodyMesh->SetAnimInstanceClass(UAstrosolSuitAnimInstance::StaticClass());
		Anim = Cast<UAstrosolSuitAnimInstance>(BodyMesh->GetAnimInstance());
	}
	if (!Anim)
	{
		LogMissing(TEXT("AstrosolSuit anim"), TEXT("Suit anim instance is missing, so the worn suit cannot play clips"));
		return;
	}

	AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	const bool bHold = Inventory && Inventory->HasConverterEquipped() && !bVisorBusy;
	const float LiveYaw = OwnerCharacter ? OwnerCharacter->GetActorRotation().Yaw : HelmetYaw;
	const float YawLag = FMath::FindDeltaAngleDegrees(LiveYaw, HelmetYaw);

	Anim->SetBodyClip(CurrentBodyClip, BodyTime, bCurrentBodyLoop);
	Anim->SetHoldTool(bHold, HoldToolClip);

	UAnimSequence* VisorClip = nullptr;
	float OverlayTime = 0.0f;
	bool bOverlay = false;
	if (bVisorBusy)
	{
		VisorClip = bVisorDown ? VisorDownClip : VisorUpClip;
		OverlayTime = VisorTime;
		bOverlay = VisorClip != nullptr;
	}
	else if (bVisorDown)
	{
		VisorClip = VisorDownClip;
		OverlayTime = ClipLength(VisorDownClip);
		bOverlay = VisorClip != nullptr;
	}
	else
	{
		VisorClip = VisorUpClip;
		OverlayTime = ClipLength(VisorUpClip);
		bOverlay = VisorClip != nullptr;
	}
	Anim->SetVisorOverlay(VisorClip, OverlayTime, bOverlay, bVisorBusy);
	Anim->SetHelmetLook(YawLag, HelmetPitch, IsFallDamagePlaying());
	// First pose this frame stays on hold_tool. Mining publishes the crosshair
	// after this pose, then ApplyConverterArmAim turns the right arm.
	Anim->ResetConverterArmAim();
}

void UAstrosolSuitComponent::RefreshSuitPose()
{
	if (!BodyMesh)
	{
		return;
	}

	// Suit pose is applied in PostPhysics. Mesh animation normally evaluates in
	// PrePhysics, so this refresh makes the live sockets match this frame.
	BodyMesh->TickAnimation(0.0f, false);
	BodyMesh->RefreshBoneTransforms();
}

void UAstrosolSuitComponent::ApplyConverterArmAim(
	float DeltaTime,
	const FVector& AimPoint,
	const FVector& MuzzleLocal,
	bool bAimValid)
{
	if (!BodyMesh)
	{
		return;
	}

	UAstrosolSuitAnimInstance* Anim = Cast<UAstrosolSuitAnimInstance>(BodyMesh->GetAnimInstance());
	if (!Anim)
	{
		LogMissing(TEXT("AstrosolSuit converter aim anim"), TEXT("Suit anim instance is missing, so the right arm cannot aim at the crosshair"));
		return;
	}

	AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	const bool bHold = Inventory && Inventory->HasConverterEquipped();
	const bool bAim = bAimValid && bHold && !bVisorBusy && bReady;
	if (bAim)
	{
		Anim->SetConverterArmAim(true, AimPoint, MuzzleLocal, DeltaTime);
	}
	else
	{
		Anim->ResetConverterArmAim();
	}

	// hold_tool is already on the skeleton from this frame's first pose. Aim
	// after that, then refresh so ToolSocket_R and the live muzzle match.
	RefreshSuitPose();
	for (USkeletalMeshComponent* Mesh : WornMeshes)
	{
		if (Mesh && Mesh->LeaderPoseComponent.Get() == BodyMesh)
		{
			Mesh->UpdateFollowerComponent();
		}
	}
	for (USkeletalMeshComponent* Leak : LeakMeshes)
	{
		if (Leak && Leak->LeaderPoseComponent.Get() == BodyMesh)
		{
			Leak->UpdateFollowerComponent();
		}
	}
}

void UAstrosolSuitComponent::DumpStandingHoldIfNeeded()
{
	if (bLoggedStandingHoldDump || !BodyMesh)
	{
		return;
	}

	AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	if (!OwnerCharacter || !Inventory || !Inventory->HasConverterEquipped())
	{
		return;
	}

	const UCharacterMovementComponent* Move = OwnerCharacter->GetCharacterMovement();
	if (!Move || !Move->IsMovingOnGround())
	{
		return;
	}

	const FVector LocalVel = OwnerCharacter->GetActorTransform().InverseTransformVectorNoScale(OwnerCharacter->GetVelocity());
	const float Horizontal = FVector(LocalVel.X, LocalVel.Y, 0.0f).Size();
	if (Horizontal > AstrosolSuit::MoveEps)
	{
		return;
	}

	bLoggedStandingHoldDump = true;

	const FTransform HandXform = BodyMesh->GetBoneTransform(TEXT("Hand_R"), RTS_World);
	const FVector HandLoc = HandXform.GetLocation();
	const FVector HandFwd = HandXform.GetUnitAxis(EAxis::X);
	FTransform SocketXform = FTransform::Identity;
	const bool bHaveSocket = GetSocketTransform(AstrosolSuit::ToolSocket, SocketXform);
	USkeletalMeshComponent* SuitArmR = FindWornMesh(TEXT("SuitArmR"));
	const USkeletalMeshComponent* Leader = SuitArmR ? Cast<USkeletalMeshComponent>(SuitArmR->LeaderPoseComponent.Get()) : nullptr;
	const FTransform ArmHandXform = SuitArmR ? SuitArmR->GetBoneTransform(TEXT("Hand_R"), RTS_World) : FTransform::Identity;
	const bool bArmMatches = SuitArmR
		&& Leader == BodyMesh
		&& ArmHandXform.GetLocation().Equals(HandLoc, 0.5f);

	const FString ClipName = CurrentBodyClip ? CurrentBodyClip->GetName() : TEXT("none");
	AstrosolLogFailure(
		TEXT("AstrosolSuit standing hold dump"),
		TEXT("UAstrosolSuitComponent::DumpStandingHoldIfNeeded"),
		FString::Printf(
			TEXT("clip=%s holdClip=%s Hand_R loc=(%.1f,%.1f,%.1f) fwd=(%.2f,%.2f,%.2f) ToolSocket_R have=%d loc=(%.1f,%.1f,%.1f) x=(%.2f,%.2f,%.2f) y=(%.2f,%.2f,%.2f) z=(%.2f,%.2f,%.2f) SuitArmR leader=%s visibleArmMatches=%d"),
			*ClipName,
			HoldToolClip ? *HoldToolClip->GetName() : TEXT("missing"),
			HandLoc.X, HandLoc.Y, HandLoc.Z,
			HandFwd.X, HandFwd.Y, HandFwd.Z,
			bHaveSocket ? 1 : 0,
			SocketXform.GetLocation().X, SocketXform.GetLocation().Y, SocketXform.GetLocation().Z,
			SocketXform.GetUnitAxis(EAxis::X).X, SocketXform.GetUnitAxis(EAxis::X).Y, SocketXform.GetUnitAxis(EAxis::X).Z,
			SocketXform.GetUnitAxis(EAxis::Y).X, SocketXform.GetUnitAxis(EAxis::Y).Y, SocketXform.GetUnitAxis(EAxis::Y).Z,
			SocketXform.GetUnitAxis(EAxis::Z).X, SocketXform.GetUnitAxis(EAxis::Z).Y, SocketXform.GetUnitAxis(EAxis::Z).Z,
			Leader ? *Leader->GetName() : TEXT("none"),
			bArmMatches ? 1 : 0));

	if (!HoldToolClip || CurrentBodyClip != HoldToolClip)
	{
		if (!bLoggedHoldPlaybackFail)
		{
			bLoggedHoldPlaybackFail = true;
			LogMissing(
				TEXT("AstrosolSuit hold playback"),
				FString::Printf(
					TEXT("Standing converter hold is playing %s instead of hold_tool"),
					*ClipName));
		}
	}
	if (!bHaveSocket)
	{
		LogMissing(TEXT("AstrosolSuit hold socket"), TEXT("ToolSocket_R is missing during standing converter hold"));
	}
	if (!SuitArmR || Leader != BodyMesh || !bArmMatches)
	{
		if (!bLoggedHoldArmMismatch)
		{
			bLoggedHoldArmMismatch = true;
			LogMissing(
				TEXT("AstrosolSuit hold arm"),
				FString::Printf(
					TEXT("Visible SuitArmR does not match SuitBody during standing hold (leader=%s match=%d)"),
					Leader ? *Leader->GetName() : TEXT("none"),
					bArmMatches ? 1 : 0));
		}
	}
}

void UAstrosolSuitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bReady)
	{
		return;
	}

	AdoptHardLandLook();
	UpdateLocomotion(DeltaTime);
	UpdateVisor(DeltaTime);
	UpdateIntegrityView();
	UpdateHelmetLag(DeltaTime);
	ApplyAnimState();
	RefreshSuitPose();
	DumpStandingHoldIfNeeded();
	FollowCamera();
	MountHelmetLamp();
}
