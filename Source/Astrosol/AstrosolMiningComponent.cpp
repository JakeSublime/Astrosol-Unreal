#include "AstrosolMiningComponent.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSuitComponent.h"
#include "AstrosolSurvivalComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "VoxelMaterial.h"
#include "VoxelTools/Gen/VoxelSphereTools.h"
#include "VoxelTools/VoxelDataTools.h"
#include "VoxelWorld.h"

namespace AstrosolMining
{
	const TCHAR* ConverterMeshes[] = {
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Barrel.SM_Barrel"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Body.SM_Body"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Bolt0.SM_Bolt0"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Bolt1.SM_Bolt1"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Bolt2.SM_Bolt2"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Bolt3.SM_Bolt3"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Bolt4.SM_Bolt4"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Bore.SM_Bore"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_ChargeWindow.SM_ChargeWindow"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Fin0.SM_Fin0"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Fin1.SM_Fin1"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Fin2.SM_Fin2"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Fin3.SM_Fin3"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Fin4.SM_Fin4"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Grip.SM_Grip"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_GuardBar.SM_GuardBar"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_GuardStem.SM_GuardStem"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Nozzle.SM_Nozzle"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_NozzleRing.SM_NozzleRing"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Pommel.SM_Pommel"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_SidePlate.SM_SidePlate"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Sleeve.SM_Sleeve"),
		TEXT("/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_TopSpine.SM_TopSpine")
	};
	constexpr int32 BeamPulseCount = 6;
	constexpr float BeamPulseSpeed = 0.42f;
	constexpr float BeamPulseLengthScale = 0.28f;
	constexpr float BeamPulseWidthScale = 0.055f;
	constexpr float BeamGlowRadiusCm = 4.6f / 3.0f;
	constexpr float BeamCoreRadiusCm = 1.8f / 3.0f;
	constexpr float EngineCylinderRadiusCm = 50.0f;
	constexpr float EngineCylinderHeightCm = 100.0f;
	constexpr float ConverterHeldLengthCm = 32.0f;
	float MissCrosshairCm()
	{
		return AstrosolGameConfig::GetFloat(TEXT("miss_crosshair_m"), 2.0f) * 100.0f;
	}

	bool ColorLooksLikeIce(const FColor& Color)
	{
		const FColor Ice = FAstrosolMoonGeneratorInstance::IceColor;
		return FMath::Abs(static_cast<int32>(Color.R) - static_cast<int32>(Ice.R)) <= 12
			&& FMath::Abs(static_cast<int32>(Color.G) - static_cast<int32>(Ice.G)) <= 12
			&& FMath::Abs(static_cast<int32>(Color.B) - static_cast<int32>(Ice.B)) <= 12;
	}
	const FLinearColor BeamBlue(0.28f, 0.72f, 1.0f, 1.0f);

	void ApplyLaserLook(UPrimitiveComponent* Mesh)
	{
		if (!Mesh)
		{
			return;
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetCastContactShadow(false);
		Mesh->SetCastInsetShadow(false);
		Mesh->SetCastHiddenShadow(false);
		Mesh->SetCastFarShadow(false);
		Mesh->SetAffectDistanceFieldLighting(false);
		Mesh->SetAffectDynamicIndirectLighting(false);
		Mesh->SetAffectIndirectLightingWhileHidden(false);
		Mesh->SetReceivesDecals(false);
		Mesh->SetVisibleInRayTracing(false);
		Mesh->SetEmissiveLightSource(false);
		Mesh->bCastDynamicShadow = false;
		Mesh->bCastStaticShadow = false;
		Mesh->bCastVolumetricTranslucentShadow = false;
		Mesh->bUseAsOccluder = false;
		Mesh->MarkRenderStateDirty();
	}

	void TintLaserMaterial(UMaterialInstanceDynamic* Mid, const TCHAR* PartName)
	{
		if (!Mid)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining beam material"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				FString::Printf(TEXT("Failed to create a dynamic unlit material for %s"), PartName));
			return;
		}
		Mid->SetVectorParameterValue(TEXT("Color"), BeamBlue);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), BeamBlue);
		Mid->SetVectorParameterValue(TEXT("EmissiveColor"), BeamBlue);
	}
}

UAstrosolMiningComponent::UAstrosolMiningComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UAstrosolMiningComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AAstrosolCharacter* OwnerCharacter = Character())
	{
		if (UAstrosolSuitComponent* Suit = OwnerCharacter->GetSuit())
		{
			AddTickPrerequisiteComponent(Suit);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining converter aim"),
				TEXT("UAstrosolMiningComponent::BeginPlay"),
				TEXT("Suit component is missing, so converter aim cannot wait for this frame's suit pose"));
		}
	}
	EnsureConverter();
	EnsureBeam();
	CacheVoxelWorld();
}

AAstrosolCharacter* UAstrosolMiningComponent::Character() const
{
	return Cast<AAstrosolCharacter>(GetOwner());
}

void UAstrosolMiningComponent::SetMineHeld(bool bHeld)
{
	bMineHeld = bHeld;
	if (!bMineHeld)
	{
		MineProgress = 0.0f;
	}
	UpdateConverterLoopSound();
}

void UAstrosolMiningComponent::SetPlaceHeld(bool bHeld)
{
	bPlaceHeld = bHeld;
}

void UAstrosolMiningComponent::StopMiningInput()
{
	bMineHeld = false;
	bPlaceHeld = false;
	MineProgress = 0.0f;
	UpdateConverterLoopSound();
}

void UAstrosolMiningComponent::UpdateConverterLoopSound()
{
	const bool bActive = bMineHeld && ConverterCanEdit() && !SelectedConsumableBlocksMining();
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->SetConverterLoop(bActive);
	}
}

void UAstrosolMiningComponent::CacheVoxelWorld()
{
	if (VoxelWorld && VoxelWorld->IsCreated())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AVoxelWorld> It(World); It; ++It)
	{
		VoxelWorld = *It;
		break;
	}
}

void UAstrosolMiningComponent::EnsureConverter()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	if (!OwnerCharacter || !Camera)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining converter"),
			TEXT("UAstrosolMiningComponent::EnsureConverter"),
			TEXT("Character or first-person camera is missing"));
		return;
	}

	if (!ConverterRoot)
	{
		ConverterRoot = NewObject<USceneComponent>(OwnerCharacter, TEXT("MatterConverterRoot"));
		if (!ConverterRoot)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining converter"),
				TEXT("UAstrosolMiningComponent::EnsureConverter"),
				TEXT("Failed to create the converter root"));
			return;
		}
		ConverterRoot->SetupAttachment(Camera);
		ConverterRoot->RegisterComponent();
		ConverterRoot->SetRelativeLocation(FVector(34.0f, 20.0f, -16.0f));
		ConverterRoot->SetRelativeRotation(FRotator::ZeroRotator);
	}

	if (ConverterRoot->GetNumChildrenComponents() == 0)
	{
		int32 Loaded = 0;
		for (const TCHAR* Path : AstrosolMining::ConverterMeshes)
		{
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
			if (!Mesh)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining converter mesh"),
					TEXT("UAstrosolMiningComponent::EnsureConverter"),
					FString::Printf(TEXT("Missing converter mesh %s"), Path));
				continue;
			}
			UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(OwnerCharacter);
			if (!Part)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining converter mesh"),
					TEXT("UAstrosolMiningComponent::EnsureConverter"),
					FString::Printf(TEXT("Failed to create converter part for %s"), Path));
				continue;
			}
			Part->SetStaticMesh(Mesh);
			if (Mesh->GetName() == TEXT("SM_Grip"))
			{
				if (UMaterialInterface* GripMat = LoadObject<UMaterialInterface>(
						nullptr,
						TEXT("/Game/Astrosol/Equipment/MatterConverter/Materials/MI_grip.MI_grip")))
				{
					Part->SetMaterial(0, GripMat);
				}
				else
				{
					AstrosolLogFailure(
						TEXT("AstrosolMining converter grip"),
						TEXT("UAstrosolMiningComponent::EnsureConverter"),
						TEXT("MI_grip is missing, so the converter grip keeps the imported material"));
				}
			}
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCastShadow(true);
			Part->SetCastHiddenShadow(false);
			Part->bCastDynamicShadow = true;
			Part->SetupAttachment(ConverterRoot);
			Part->RegisterComponent();
			++Loaded;
		}
		if (Loaded == 0)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining converter mesh"),
				TEXT("UAstrosolMiningComponent::EnsureConverter"),
				TEXT("No converter meshes loaded"));
		}
		else
		{
			FBox Combined(ForceInit);
			TArray<USceneComponent*> ChildComponents;
			ConverterRoot->GetChildrenComponents(false, ChildComponents);
			for (USceneComponent* Child : ChildComponents)
			{
				if (UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child))
				{
					if (UStaticMesh* Mesh = Part->GetStaticMesh())
					{
						const FTransform PartTransform(
							Part->GetRelativeRotation(),
							Part->GetRelativeLocation(),
							Part->GetRelativeScale3D());
						Combined += Mesh->GetBounds().GetBox().TransformBy(PartTransform);
					}
				}
			}

			if (!Combined.IsValid)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining converter bounds"),
					TEXT("UAstrosolMiningComponent::EnsureConverter"),
					TEXT("Loaded converter meshes have no bounds"));
			}
			else
			{
				auto PartLocalCenter = [](UStaticMeshComponent* Part) -> FVector
				{
					if (!Part || !Part->GetStaticMesh())
					{
						return FVector::ZeroVector;
					}
					const FTransform PartTransform(
						Part->GetRelativeRotation(),
						Part->GetRelativeLocation(),
						Part->GetRelativeScale3D());
					return PartTransform.TransformPosition(Part->GetStaticMesh()->GetBounds().Origin);
				};

				auto FindPart = [&](const TCHAR* MeshName) -> UStaticMeshComponent*
				{
					for (USceneComponent* Child : ChildComponents)
					{
						UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
						if (Part && Part->GetStaticMesh() && Part->GetStaticMesh()->GetName() == MeshName)
						{
							return Part;
						}
					}
					return nullptr;
				};

				const FVector AssemblyCenter = Combined.GetCenter();
				if (AssemblyCenter.Size() > 8.0f)
				{
					for (USceneComponent* Child : ChildComponents)
					{
						if (Child && Child != Muzzle)
						{
							Child->SetRelativeLocation(Child->GetRelativeLocation() - AssemblyCenter);
						}
					}
				}

				UStaticMeshComponent* PommelPart = FindPart(TEXT("SM_Pommel"));
				UStaticMeshComponent* NozzlePart = FindPart(TEXT("SM_Nozzle"));
				UStaticMeshComponent* BodyPart = FindPart(TEXT("SM_Body"));
				UStaticMeshComponent* ChargePart = FindPart(TEXT("SM_ChargeWindow"));
				UStaticMeshComponent* SpinePart = FindPart(TEXT("SM_TopSpine"));

				FVector ToolForward = FVector::ForwardVector;
				if (PommelPart && NozzlePart)
				{
					ToolForward = (PartLocalCenter(NozzlePart) - PartLocalCenter(PommelPart)).GetSafeNormal();
				}
				if (ToolForward.IsNearlyZero())
				{
					const FVector Extent = Combined.GetExtent();
					if (Extent.Y >= Extent.X && Extent.Y >= Extent.Z)
					{
						ToolForward = FVector::RightVector;
					}
					else if (Extent.Z >= Extent.X && Extent.Z >= Extent.Y)
					{
						ToolForward = FVector::UpVector;
					}
					AstrosolLogFailure(
						TEXT("AstrosolMining converter aim"),
						TEXT("UAstrosolMiningComponent::EnsureConverter"),
						TEXT("Nozzle and pommel mesh centers did not give a barrel axis, so the held converter used the longest mesh bounds"));
				}

				FVector ToolUp = FVector::UpVector;
				if (ChargePart && BodyPart)
				{
					ToolUp = PartLocalCenter(ChargePart) - PartLocalCenter(BodyPart);
				}
				else if (SpinePart && BodyPart)
				{
					ToolUp = PartLocalCenter(SpinePart) - PartLocalCenter(BodyPart);
				}
				ToolUp = (ToolUp - ToolForward * FVector::DotProduct(ToolUp, ToolForward)).GetSafeNormal();
				if (ToolUp.IsNearlyZero())
				{
					ToolUp = FVector::UpVector;
					if (FMath::Abs(FVector::DotProduct(ToolUp, ToolForward)) > 0.95f)
					{
						ToolUp = FVector::RightVector;
					}
					ToolUp = (ToolUp - ToolForward * FVector::DotProduct(ToolUp, ToolForward)).GetSafeNormal();
					AstrosolLogFailure(
						TEXT("AstrosolMining converter aim"),
						TEXT("UAstrosolMiningComponent::EnsureConverter"),
						TEXT("Charge window and body did not give a tool-up axis, so the held converter used a fallback up"));
				}

				const FQuat Align = FRotationMatrix::MakeFromXZ(ToolForward, ToolUp).ToQuat().Inverse();
				for (USceneComponent* Child : ChildComponents)
				{
					if (!Child || Child == Muzzle)
					{
						continue;
					}
					Child->SetRelativeLocation(Align.RotateVector(Child->GetRelativeLocation()));
					Child->SetRelativeRotation((Align * Child->GetRelativeRotation().Quaternion()).Rotator());
				}
				ConverterRoot->SetRelativeRotation(FRotator::ZeroRotator);

				if (NozzlePart)
				{
					const FVector AimedNozzle = PartLocalCenter(NozzlePart);
					if (AimedNozzle.X < 1.0f)
					{
						AstrosolLogFailure(
							TEXT("AstrosolMining converter aim"),
							TEXT("UAstrosolMiningComponent::EnsureConverter"),
							FString::Printf(
								TEXT("After alignment the nozzle center is (%.1f, %.1f, %.1f), so the barrel is not along camera forward"),
								AimedNozzle.X,
								AimedNozzle.Y,
								AimedNozzle.Z));
					}
				}

				const float Longest = Combined.GetSize().GetMax();
				if (Longest > 0.01f)
				{
					ConverterRoot->SetRelativeScale3D(FVector(AstrosolMining::ConverterHeldLengthCm / Longest));
				}
				else
				{
					AstrosolLogFailure(
						TEXT("AstrosolMining converter scale"),
						TEXT("UAstrosolMiningComponent::EnsureConverter"),
						TEXT("Converter bounds are too small to scale into the first-person view"));
				}

				ConverterRoot->SetRelativeLocation(FVector(34.0f, 20.0f, -16.0f));
			}
		}
	}

	if (!Muzzle)
	{
		Muzzle = NewObject<USceneComponent>(OwnerCharacter, TEXT("MatterConverterMuzzle"));
		if (Muzzle)
		{
			Muzzle->SetupAttachment(ConverterRoot);
			Muzzle->RegisterComponent();
			FVector MuzzleLocal(16.0f, 0.0f, 0.0f);
			TArray<USceneComponent*> ChildComponents;
			ConverterRoot->GetChildrenComponents(false, ChildComponents);
			bool bFoundNozzle = false;
			for (USceneComponent* Child : ChildComponents)
			{
				UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
				if (Part && Part->GetStaticMesh() && Part->GetStaticMesh()->GetName() == TEXT("SM_Nozzle"))
				{
					const FTransform PartTransform(
						Part->GetRelativeRotation(),
						Part->GetRelativeLocation(),
						Part->GetRelativeScale3D());
					MuzzleLocal = PartTransform.TransformPosition(Part->GetStaticMesh()->GetBounds().Origin);
					const FVector NozzleExtent = Part->GetStaticMesh()->GetBounds().BoxExtent;
					MuzzleLocal.X += FMath::Max(NozzleExtent.GetMax() * 0.35f, 1.0f);
					bFoundNozzle = true;
					break;
				}
			}
			if (!bFoundNozzle)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining converter muzzle"),
					TEXT("UAstrosolMiningComponent::EnsureConverter"),
					TEXT("Nozzle mesh was missing, so the beam starts from a fallback muzzle offset"));
			}
			Muzzle->SetRelativeLocation(MuzzleLocal);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining converter muzzle"),
				TEXT("UAstrosolMiningComponent::EnsureConverter"),
				TEXT("Failed to create the converter muzzle"));
		}
	}

	if (UAstrosolSuitComponent* Suit = OwnerCharacter->GetSuit())
	{
		USkeletalMeshComponent* SocketMesh = Suit->FindSocketMesh(TEXT("ToolSocket_R"));
		if (Suit->IsReady() && SocketMesh && SocketMesh->DoesSocketExist(TEXT("ToolSocket_R")) && ConverterRoot)
		{
			if (ConverterRoot->GetAttachParent() != SocketMesh || ConverterRoot->GetAttachSocketName() != TEXT("ToolSocket_R"))
			{
				ConverterRoot->AttachToComponent(
					SocketMesh,
					FAttachmentTransformRules::SnapToTargetNotIncludingScale,
					TEXT("ToolSocket_R"));
				ConverterRoot->SetRelativeLocation(FVector::ZeroVector);
				ConverterRoot->SetRelativeRotation(FRotator::ZeroRotator);
			}
		}
	}
}

void UAstrosolMiningComponent::EnsureBeam()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return;
	}

	UStaticMesh* CylinderMesh = nullptr;
	if (!BeamGlowCylinder || !BeamCoreCylinder)
	{
		CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		if (!CylinderMesh)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining beam cylinder"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				TEXT("Engine cylinder mesh is missing"));
		}
	}

	auto MakeBeamCylinder = [&](TObjectPtr<UStaticMeshComponent>& Cylinder, const TCHAR* Name)
	{
		if (Cylinder || !CylinderMesh)
		{
			return;
		}
		Cylinder = NewObject<UStaticMeshComponent>(OwnerCharacter, Name);
		if (!Cylinder)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining beam cylinder"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				FString::Printf(TEXT("Failed to create %s"), Name));
			return;
		}
		Cylinder->SetStaticMesh(CylinderMesh);
		AstrosolMining::ApplyLaserLook(Cylinder);
		Cylinder->SetupAttachment(OwnerCharacter->GetRootComponent());
		Cylinder->RegisterComponent();
		Cylinder->SetUsingAbsoluteLocation(true);
		Cylinder->SetUsingAbsoluteRotation(true);
		Cylinder->SetUsingAbsoluteScale(true);
		Cylinder->SetVisibility(false);
		Cylinder->SetHiddenInGame(true);
	};
	MakeBeamCylinder(BeamGlowCylinder, TEXT("MatterBeamGlow"));
	MakeBeamCylinder(BeamCoreCylinder, TEXT("MatterBeamCore"));

	if (!FaceMesh)
	{
		FaceMesh = NewObject<UProceduralMeshComponent>(OwnerCharacter, TEXT("AimedFace"));
		if (FaceMesh)
		{
			FaceMesh->SetupAttachment(OwnerCharacter->GetRootComponent());
			FaceMesh->RegisterComponent();
			FaceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			FaceMesh->SetCastShadow(false);
			FaceMesh->SetUsingAbsoluteLocation(true);
			FaceMesh->SetUsingAbsoluteRotation(true);
			FaceMesh->SetUsingAbsoluteScale(true);
			FaceMesh->SetWorldTransform(FTransform::Identity);
			FaceMesh->SetVisibility(false);
		}
	}

	if (!BeamMaterial)
	{
		BeamMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/LevelColorationUnlitMaterial.LevelColorationUnlitMaterial"));
		if (!BeamMaterial)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining beam material"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				TEXT("Unlit beam material is missing, so the beam tried the unlit translucent fallback"));
			BeamMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
		}
		if (!BeamMaterial)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining beam material"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				TEXT("Unlit translucent beam material is missing, so the beam tried the unlit debug mesh fallback"));
			BeamMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/DebugMeshMaterial.DebugMeshMaterial"));
		}
		if (!BeamMaterial)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining beam material"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				TEXT("No unlit beam material loaded, so the laser cannot drop lighting and shading"));
		}
	}
	if (!PulseMaterial)
	{
		PulseMaterial = BeamMaterial;
		if (!PulseMaterial)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining pulse material"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				TEXT("Unlit pulse material is missing"));
		}
	}
	if (!FaceMaterial)
	{
		FaceMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"));
		if (!FaceMaterial)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining face material"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				TEXT("Vertex color face outline material is missing"));
		}
	}
	if (FaceMesh && FaceMaterial)
	{
		FaceMesh->SetMaterial(0, FaceMaterial);
	}
	if (BeamGlowCylinder && BeamMaterial && !BeamGlowMid)
	{
		BeamGlowCylinder->SetMaterial(0, BeamMaterial);
		BeamGlowMid = BeamGlowCylinder->CreateAndSetMaterialInstanceDynamic(0);
		AstrosolMining::TintLaserMaterial(BeamGlowMid, TEXT("MatterBeamGlow"));
	}
	if (BeamCoreCylinder && BeamMaterial && !BeamCoreMid)
	{
		BeamCoreCylinder->SetMaterial(0, BeamMaterial);
		BeamCoreMid = BeamCoreCylinder->CreateAndSetMaterialInstanceDynamic(0);
		AstrosolMining::TintLaserMaterial(BeamCoreMid, TEXT("MatterBeamCore"));
	}

	if (BeamPulses.Num() == 0)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		if (!Sphere)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining beam pulse"),
				TEXT("UAstrosolMiningComponent::EnsureBeam"),
				TEXT("Engine sphere mesh is missing"));
			return;
		}
		for (int32 Index = 0; Index < AstrosolMining::BeamPulseCount; ++Index)
		{
			UStaticMeshComponent* Pulse = NewObject<UStaticMeshComponent>(OwnerCharacter);
			if (!Pulse)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining beam pulse"),
					TEXT("UAstrosolMiningComponent::EnsureBeam"),
					TEXT("Failed to create a beam pulse"));
				continue;
			}
			Pulse->SetStaticMesh(Sphere);
			AstrosolMining::ApplyLaserLook(Pulse);
			Pulse->SetupAttachment(OwnerCharacter->GetRootComponent());
			Pulse->RegisterComponent();
			Pulse->SetUsingAbsoluteLocation(true);
			Pulse->SetUsingAbsoluteRotation(true);
			Pulse->SetUsingAbsoluteScale(true);
			Pulse->SetVisibility(false);
			Pulse->SetHiddenInGame(true);
			if (PulseMaterial)
			{
				Pulse->SetMaterial(0, PulseMaterial);
			}
			AstrosolMining::TintLaserMaterial(
				Pulse->CreateAndSetMaterialInstanceDynamic(0),
				TEXT("MatterBeamPulse"));
			BeamPulses.Add(Pulse);
		}
	}
}

bool UAstrosolMiningComponent::ConverterCanEdit() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	const UAstrosolSuitComponent* Suit = OwnerCharacter ? OwnerCharacter->GetSuit() : nullptr;
	if (Suit && Suit->IsVisorBusy())
	{
		return false;
	}
	return Inventory && Inventory->HasConverterEquipped();
}

bool UAstrosolMiningComponent::SelectedConsumableBlocksMining() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	return Inventory && AstrosolItems::IsConsumable(Inventory->GetSelectedHotbarItem());
}

EAstrosolItemId UAstrosolMiningComponent::CurrentMineMaterial() const
{
	if (!VoxelWorld || !VoxelWorld->IsCreated() || !bHasAim)
	{
		return EAstrosolItemId::Regolith;
	}

	FVoxelMaterial Material;
	UVoxelDataTools::GetMaterial(Material, VoxelWorld, AimVoxel);
	if (AstrosolMining::ColorLooksLikeIce(Material.GetColor()))
	{
		return EAstrosolItemId::Ice;
	}
	return EAstrosolItemId::Regolith;
}

void UAstrosolMiningComponent::UpdateConverterVisibility()
{
	const bool bShow = ConverterCanEdit();
	bConverterVisible = bShow;
	if (ConverterRoot)
	{
		ConverterRoot->SetVisibility(bShow, true);
		ConverterRoot->SetHiddenInGame(!bShow, true);
	}
	if (Muzzle)
	{
		Muzzle->SetVisibility(bShow, true);
		Muzzle->SetHiddenInGame(!bShow, true);
	}
}

FVector UAstrosolMiningComponent::CrosshairPoint() const
{
	if (bHasAim)
	{
		return AimPoint;
	}

	const AAstrosolCharacter* OwnerCharacter = Character();
	const UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	if (!Camera)
	{
		return FVector::ZeroVector;
	}
	return Camera->GetComponentLocation() + Camera->GetForwardVector() * AstrosolMining::MissCrosshairCm();
}

void UAstrosolMiningComponent::KeepConverterOnSocketIdentity()
{
	if (!ConverterRoot)
	{
		return;
	}
	if (ConverterRoot->GetAttachSocketName() != TEXT("ToolSocket_R"))
	{
		return;
	}
	ConverterRoot->SetRelativeLocation(FVector::ZeroVector);
	ConverterRoot->SetRelativeRotation(FRotator::ZeroRotator);
}

void UAstrosolMiningComponent::AimHeldArmAtCrosshair(float DeltaTime)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolSuitComponent* Suit = OwnerCharacter ? OwnerCharacter->GetSuit() : nullptr;
	if (!Suit)
	{
		return;
	}

	KeepConverterOnSocketIdentity();
	const FVector MuzzleLocal = Muzzle ? Muzzle->GetRelativeLocation() : FVector::ZeroVector;
	const bool bAimValid = bConverterVisible && ConverterCanEdit();
	Suit->ApplyConverterArmAim(DeltaTime, CrosshairPoint(), MuzzleLocal, bAimValid);
	KeepConverterOnSocketIdentity();
}

void UAstrosolMiningComponent::UpdateAim()
{
	bHasAim = false;
	AimMaterial = EAstrosolItemId::None;
	AAstrosolCharacter* OwnerCharacter = Character();
	UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	UWorld* World = GetWorld();
	if (!OwnerCharacter || !Camera || !World)
	{
		return;
	}

	CacheVoxelWorld();
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * AstrosolItems::MineReachCmFromConfig();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolMineAim), true, OwnerCharacter);
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)
		|| World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params);
	if (!bHit)
	{
		return;
	}

	bHasAim = true;
	AimPoint = Hit.ImpactPoint;
	AimNormal = Hit.ImpactNormal.GetSafeNormal();
	if (VoxelWorld && VoxelWorld->IsCreated())
	{
		AimVoxel = VoxelWorld->GlobalToLocal(Hit.ImpactPoint - AimNormal * 2.0f, EVoxelWorldCoordinatesRounding::RoundToNearest);
	}
	AimMaterial = CurrentMineMaterial();
}

void UAstrosolMiningComponent::AdvanceMine(float DeltaTime)
{
	if (!bHasAim || !ConverterCanEdit() || SelectedConsumableBlocksMining())
	{
		MineProgress = 0.0f;
		return;
	}

	const float Need = AstrosolItems::MineSeconds(AimMaterial) * AstrosolItems::ConverterMultiplier();
	if (Need <= 0.0f)
	{
		MineProgress = 0.0f;
		return;
	}

	MineProgress += DeltaTime;
	if (MineProgress >= Need)
	{
		if (FinishMine())
		{
			MineProgress = 0.0f;
		}
		else
		{
			MineProgress = Need;
		}
	}
}

bool UAstrosolMiningComponent::FinishMine()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	if (!Inventory || !Survival || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining break"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			TEXT("Inventory, survival, or voxel world is missing"));
		return false;
	}

	const EAstrosolItemId YieldId = AstrosolItems::YieldItemId(AimMaterial);
	if (YieldId == EAstrosolItemId::None)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining yield"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			TEXT("Aimed voxel has no yield item in the content registry, so the voxel stayed"));
		return false;
	}

	if (!Inventory->CanAddItem(YieldId, 1))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining backpack full"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			TEXT("Backpack has no room for the mined material, so the voxel stayed"));
		return false;
	}

	const float Cost = AstrosolItems::MineEnergyCost(AimMaterial);
	if (Survival->GetSuitEnergy() < Cost)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining energy"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			TEXT("Suit energy is too low to finish the break"));
		return false;
	}

	UVoxelSphereTools::RemoveSphereAsync(
		VoxelWorld,
		AimPoint,
		AstrosolItems::MineEditRadiusCm,
		FOnVoxelToolComplete_WithModifiedValues(),
		nullptr,
		false,
		false,
		true,
		true);

	if (!Survival->ConsumeSuitEnergy(Cost) || !Inventory->AddItem(YieldId, 1))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining deposit"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			TEXT("Break spent or deposit failed after the voxel edit started"));
		return false;
	}
	UAstrosolSoundBoard::PlayMine(this);
	return true;
}

void UAstrosolMiningComponent::TryPlace()
{
	if (PlaceWait > 0.0f || !bHasAim || !ConverterCanEdit())
	{
		return;
	}
	if (FinishPlace())
	{
		PlaceWait = AstrosolItems::PlaceCooldownFromConfig();
		if (UWorld* World = GetWorld())
		{
			PlaceBeamUntil = World->GetTimeSeconds() + AstrosolItems::PlaceBeamSeconds;
		}
	}
}

bool UAstrosolMiningComponent::FinishPlace()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	if (!Inventory || !Survival || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining place"),
			TEXT("UAstrosolMiningComponent::FinishPlace"),
			TEXT("Inventory, survival, or voxel world is missing"));
		return false;
	}

	const EAstrosolItemId Selected = Inventory->GetSelectedHotbarItem();
	if (!AstrosolItems::IsPlaceable(Selected) || Inventory->CountItem(Selected) <= 0)
	{
		return false;
	}

	const FVector PlaceAt = AimPoint + AimNormal * (AstrosolItems::MineEditRadiusCm * 0.55f);
	if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
	{
		const FVector CapsuleCenter = Capsule->GetComponentLocation();
		const float Radius = Capsule->GetScaledCapsuleRadius() + AstrosolItems::MineEditRadiusCm;
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight() + AstrosolItems::MineEditRadiusCm;
		if (FMath::Abs(PlaceAt.Z - CapsuleCenter.Z) < HalfHeight
			&& FVector::Dist2D(PlaceAt, CapsuleCenter) < Radius)
		{
			return false;
		}
	}

	const float Cost = AstrosolItems::MineEnergyCost(Selected) * 0.5f;
	if (Survival->GetSuitEnergy() < Cost)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining place energy"),
			TEXT("UAstrosolMiningComponent::FinishPlace"),
			TEXT("Suit energy is too low to place"));
		return false;
	}

	if (!Inventory->RemoveItem(Selected, 1))
	{
		return false;
	}

	UVoxelSphereTools::AddSphereAsync(
		VoxelWorld,
		PlaceAt,
		AstrosolItems::MineEditRadiusCm,
		FOnVoxelToolComplete_WithModifiedValues(),
		nullptr,
		false,
		false,
		true,
		true);

	if (!Survival->ConsumeSuitEnergy(Cost))
	{
		Inventory->AddItem(Selected, 1);
		AstrosolLogFailure(
			TEXT("AstrosolMining place spend"),
			TEXT("UAstrosolMiningComponent::FinishPlace"),
			TEXT("Place energy spend failed after the material was taken"));
		return false;
	}
	UAstrosolSoundBoard::PlayPlace(this);
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->PlayConverterBlip();
	}
	return true;
}

void UAstrosolMiningComponent::DrawBeam(bool bTake)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UWorld* World = GetWorld();
	if (!OwnerCharacter || !World || !Muzzle || !BeamGlowCylinder || !BeamCoreCylinder)
	{
		HideBeam();
		return;
	}

	const FVector From = Muzzle->GetComponentLocation();
	const FVector To = CrosshairPoint();
	const FVector Axis = (To - From).GetSafeNormal();
	const float Length = FVector::Dist(From, To);
	if (Length < 8.0f || Axis.IsNearlyZero())
	{
		HideBeam();
		return;
	}

	const FQuat CylinderRotation = FQuat::FindBetweenNormals(FVector::UpVector, Axis);
	const FVector Mid = FMath::Lerp(From, To, 0.5f);
	auto PlaceCylinder = [&](UStaticMeshComponent* Cylinder, float RadiusCm)
	{
		if (!Cylinder)
		{
			return;
		}
		Cylinder->SetWorldLocation(Mid);
		Cylinder->SetWorldRotation(CylinderRotation);
		Cylinder->SetWorldScale3D(FVector(
			RadiusCm / AstrosolMining::EngineCylinderRadiusCm,
			RadiusCm / AstrosolMining::EngineCylinderRadiusCm,
			Length / AstrosolMining::EngineCylinderHeightCm));
		Cylinder->SetHiddenInGame(false);
		Cylinder->SetVisibility(true);
	};
	PlaceCylinder(BeamGlowCylinder, AstrosolMining::BeamGlowRadiusCm);
	PlaceCylinder(BeamCoreCylinder, AstrosolMining::BeamCoreRadiusCm);

	const float Time = World->GetTimeSeconds();
	const FRotator PulseRotation = Axis.Rotation();
	for (int32 Index = 0; Index < BeamPulses.Num(); ++Index)
	{
		UStaticMeshComponent* Pulse = BeamPulses[Index];
		if (!Pulse)
		{
			continue;
		}
		float T = FMath::Fmod(Time * AstrosolMining::BeamPulseSpeed + static_cast<float>(Index) / BeamPulses.Num(), 1.0f);
		if (bTake)
		{
			T = 1.0f - T;
		}
		Pulse->SetWorldLocation(FMath::Lerp(From, To, T));
		Pulse->SetWorldRotation(PulseRotation);
		Pulse->SetWorldScale3D(FVector(
			AstrosolMining::BeamPulseLengthScale,
			AstrosolMining::BeamPulseWidthScale,
			AstrosolMining::BeamPulseWidthScale));
		Pulse->SetHiddenInGame(false);
		Pulse->SetVisibility(true);
	}
}

void UAstrosolMiningComponent::HideBeam()
{
	auto HideCylinder = [](UStaticMeshComponent* Cylinder)
	{
		if (Cylinder)
		{
			Cylinder->SetVisibility(false);
			Cylinder->SetHiddenInGame(true);
		}
	};
	HideCylinder(BeamGlowCylinder);
	HideCylinder(BeamCoreCylinder);
	for (UStaticMeshComponent* Pulse : BeamPulses)
	{
		if (Pulse)
		{
			Pulse->SetVisibility(false);
			Pulse->SetHiddenInGame(true);
		}
	}
}

void UAstrosolMiningComponent::DrawFaceOutline()
{
	if (!FaceMesh || !bHasAim)
	{
		HideFaceOutline();
		return;
	}

	FaceMesh->SetWorldTransform(FTransform::Identity);

	FVector Tangent = FVector::CrossProduct(AimNormal, FVector::UpVector).GetSafeNormal();
	if (Tangent.IsNearlyZero())
	{
		Tangent = FVector::CrossProduct(AimNormal, FVector::RightVector).GetSafeNormal();
	}
	const FVector Bitangent = FVector::CrossProduct(AimNormal, Tangent).GetSafeNormal();
	const FVector Center = AimPoint + AimNormal * 1.5f;
	const float Half = 18.0f;
	const float Line = 1.2f;
	const FVector Outer[4] = {
		Center - Tangent * Half - Bitangent * Half,
		Center + Tangent * Half - Bitangent * Half,
		Center + Tangent * Half + Bitangent * Half,
		Center - Tangent * Half + Bitangent * Half
	};

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const int32 Next = (Index + 1) % 4;
		const FVector InA = Outer[Index] + (Center - Outer[Index]).GetSafeNormal() * Line;
		const FVector InB = Outer[Next] + (Center - Outer[Next]).GetSafeNormal() * Line;
		const int32 Base = Vertices.Num();
		Vertices.Add(Outer[Index]);
		Vertices.Add(Outer[Next]);
		Vertices.Add(InB);
		Vertices.Add(InA);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			Normals.Add(AimNormal);
			UV.Add(FVector2D::ZeroVector);
			Colors.Add(FLinearColor(0.95f, 0.98f, 1.0f, 1.0f));
		}
		Triangles.Add(Base);
		Triangles.Add(Base + 1);
		Triangles.Add(Base + 2);
		Triangles.Add(Base);
		Triangles.Add(Base + 2);
		Triangles.Add(Base + 3);
	}
	FaceMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UV, Colors, Tangents, false);
	FaceMesh->SetVisibility(true);
}

void UAstrosolMiningComponent::HideFaceOutline()
{
	if (FaceMesh)
	{
		FaceMesh->SetVisibility(false);
	}
}

void UAstrosolMiningComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return;
	}

	if (PlaceWait > 0.0f)
	{
		PlaceWait = FMath::Max(0.0f, PlaceWait - DeltaTime);
	}

	EnsureConverter();
	EnsureBeam();
	UpdateConverterVisibility();
	UpdateConverterLoopSound();

	const UAstrosolSuitComponent* Suit = OwnerCharacter->GetSuit();
	const bool bVisorBusy = Suit && Suit->IsVisorBusy();
	if (OwnerCharacter->IsInventoryOpen() || OwnerCharacter->IsCheatMenuOpen() || bVisorBusy)
	{
		bHasAim = false;
		AimHeldArmAtCrosshair(DeltaTime);
		StopMiningInput();
		HideBeam();
		HideFaceOutline();
		return;
	}

	UpdateAim();
	AimHeldArmAtCrosshair(DeltaTime);
	if (bHasAim && ConverterCanEdit())
	{
		DrawFaceOutline();
	}
	else
	{
		HideFaceOutline();
	}

	if (bMineHeld && SelectedConsumableBlocksMining())
	{
		MineProgress = 0.0f;
		UpdateConverterLoopSound();
		HideBeam();
		return;
	}

	if (bMineHeld && ConverterCanEdit())
	{
		AdvanceMine(DeltaTime);
		DrawBeam(true);
		return;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (bPlaceHeld && ConverterCanEdit())
	{
		TryPlace();
		DrawBeam(false);
		return;
	}

	if (Now < PlaceBeamUntil && ConverterCanEdit())
	{
		DrawBeam(false);
		return;
	}

	HideBeam();
}
