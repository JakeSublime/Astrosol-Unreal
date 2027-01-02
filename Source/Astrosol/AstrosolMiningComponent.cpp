#include "AstrosolMiningComponent.h"

#include "AstrosolMinimap.h"
#include "AstrosolDropPod.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolConverterBeam.h"
#include "AstrosolItemDefinition.h"
#include "AstrosolDevFlags.h"
#include "AstrosolFootprints.h"
#include "AstrosolGameConfig.h"
#include "AstrosolHudWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolBuildCube.h"
#include "AstrosolCableRun.h"
#include "AstrosolMachine.h"
#include "AstrosolMeteorField.h"
#include "AstrosolRoom.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolDustComponent.h"
#include "AstrosolRockField.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSuitComponent.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolTerrainMaterials.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "VoxelMaterial.h"
#include "VoxelRender/IVoxelLODManager.h"
#include "VoxelTools/Gen/VoxelSphereTools.h"
#include "VoxelTools/VoxelBlueprintLibrary.h"
#include "VoxelTools/VoxelDataTools.h"
#include "VoxelTools/VoxelPaintMaterial.h"
#include "VoxelTools/VoxelToolHelpers.h"
#include "VoxelUtilities/VoxelBaseUtilities.h"
#include "VoxelUtilities/VoxelMaterialUtilities.h"
#include "VoxelUtilities/VoxelVectorUtilities.h"
#include "VoxelContainers/VoxelStaticArray.h"
#include "VoxelData/VoxelData.h"
#include "VoxelData/VoxelDataLock.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelIntBox.h"
#include "VoxelItemStack.h"
#include "VoxelValue.h"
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
	// Every converter part is modeled in the space of ToolSocket_R, in centimeters:
	// +X is the muzzle and +Z is up. Used only when SM_Bore is missing.
	const FVector ConverterFallbackMuzzle(14.1, 0.0, 5.8);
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

	constexpr int32 BedrockMaterialIndex = 2;

	FName KeyForMaterialIndex(int32 Index)
	{
		return AstrosolTerrainMaterials::Get().KeyFor(Index);
	}

	int32 MaterialIndexForKey(FName Key)
	{
		return AstrosolTerrainMaterials::Get().IndexFor(Key);
	}

	bool IndexIsBedrock(int32 Index)
	{
		if (Index == BedrockMaterialIndex)
		{
			return true;
		}
		const FAstrosolTerrainTable& Table = AstrosolTerrainMaterials::Get();
		return Table.Kinds.IsValidIndex(Index) && Table.Kinds[Index] == FAstrosolTerrainTable::EKind::Bedrock;
	}

	bool KeyIsBedrock(FName Key)
	{
		if (Key.IsNone())
		{
			return false;
		}
		const FAstrosolTerrainTable& Table = AstrosolTerrainMaterials::Get();
		if (Key == Table.KeyFor(BedrockMaterialIndex) || Key == Table.KeyFor(FAstrosolTerrainTable::BedrockIndex))
		{
			return true;
		}
		return IndexIsBedrock(Table.IndexFor(Key));
	}

	EAstrosolItemId ResolveItemKey(const FString& Id)
	{
		if (Id.IsEmpty())
		{
			return EAstrosolItemId::None;
		}
		EAstrosolItemId Item = AstrosolItems::ItemIdFromKey(FName(*Id));
		if (Item == EAstrosolItemId::None && !Id.StartsWith(TEXT("astrosol:")))
		{
			Item = AstrosolItems::ItemIdFromKey(FName(*(FString(TEXT("astrosol:")) + Id)));
		}
		return Item;
	}

	int32 IndexOnChannel(const FVoxelMaterial& Material, int32 Channel)
	{
		switch (Channel)
		{
		case 1: return Material.GetMultiIndex_Index1();
		case 2: return Material.GetMultiIndex_Index2();
		case 3: return Material.GetMultiIndex_Index3();
		default: return Material.GetMultiIndex_Index0();
		}
	}

	int32 DominantMultiIndex(const FVoxelMaterial& Material)
	{
		const TVoxelStaticArray<float, 4> Strengths = FVoxelUtilities::GetMultiIndexStrengths(Material);
		int32 BestOreChannel = INDEX_NONE;
		float BestOreStrength = 0.0f;
		int32 BestChannel = 0;
		for (int32 Channel = 0; Channel < 4; ++Channel)
		{
			if (Strengths[Channel] > Strengths[BestChannel])
			{
				BestChannel = Channel;
			}
			const int32 Index = IndexOnChannel(Material, Channel);
			if (AstrosolTerrainMaterials::Get().IsOre(Index) && Strengths[Channel] > BestOreStrength)
			{
				BestOreChannel = Channel;
				BestOreStrength = Strengths[Channel];
			}
		}
		if (BestOreChannel != INDEX_NONE && BestOreStrength > 0.05f)
		{
			return IndexOnChannel(Material, BestOreChannel);
		}
		return IndexOnChannel(Material, BestChannel);
	}

	const FIntVector MineAxisDirs[6] = {
		FIntVector(1, 0, 0),
		FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0),
		FIntVector(0, -1, 0),
		FIntVector(0, 0, 1),
		FIntVector(0, 0, -1)
	};
	const TCHAR* FreezeLodsCVarName = TEXT("voxel.lod.FreezeLODs");
	constexpr float MineHoleVisibleTargetMs = 40.0f;

	FVoxelIntBox MineEditedBoundsFromModifiedValues(
		const TArray<FModifiedVoxelValue>& ModifiedValues,
		const FVoxelIntBox& ToolBounds)
	{
		if (ModifiedValues.Num() == 0)
		{
			static bool bLoggedEmptyModifiedMineValues = false;
			if (!bLoggedEmptyModifiedMineValues)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining remesh bounds"),
					TEXT("AstrosolMining::MineEditedBoundsFromModifiedValues"),
					TEXT("RemoveSphere recorded no modified voxels, so remesh bounds fell back to the sphere tool box"));
				bLoggedEmptyModifiedMineValues = true;
			}
			return ToolBounds;
		}
		return UVoxelToolsBase::GetModifiedVoxelValuesBounds(ModifiedValues);
	}

	void MergeMineEditedBounds(FVoxelIntBox& EditedBounds, const FVoxelIntBox& AddedBounds)
	{
		if (!AddedBounds.IsValid())
		{
			return;
		}
		EditedBounds = EditedBounds.IsValid() ? EditedBounds + AddedBounds : AddedBounds;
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
	bLoggedOpenRefuse = false;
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

void UAstrosolMiningComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearCablePending();
	ClearMineHud();
	PendingMineRemeshHolds = 1;
	ResumeStreamingAfterMineRemesh();
	Super::EndPlay(EndPlayReason);
}

void UAstrosolMiningComponent::ClearCablePending()
{
	bCablePending = false;
	PendingCablePoint = FVector::ZeroVector;
	if (AAstrosolCableRun* Tack = PendingCableTack.Get())
	{
		Tack->Destroy();
	}
	PendingCableTack.Reset();
}

void UAstrosolMiningComponent::ShowCableTack(const FVector& AtCm)
{
	ClearCablePending();
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining cable tack"),
			TEXT("UAstrosolMiningComponent::ShowCableTack"),
			TEXT("World is missing, so the pending cable tack cannot be shown"));
		return;
	}
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAstrosolCableRun* Tack = World->SpawnActor<AAstrosolCableRun>(AtCm, FRotator::ZeroRotator, Spawn);
	if (!Tack)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining cable tack"),
			TEXT("UAstrosolMiningComponent::ShowCableTack"),
			TEXT("The pending cable tack could not be spawned"));
		return;
	}
	Tack->SetupTack(AtCm);
	PendingCableTack = Tack;
	bCablePending = true;
	PendingCablePoint = AtCm;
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

FName UAstrosolMiningComponent::TerrainKeyAt(const FVector& WorldPoint, const FVector& Normal) const
{
	AVoxelWorld* WorldActor = VoxelWorld;
	if (!WorldActor)
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				WorldActor = *It;
				break;
			}
		}
	}
	if (!WorldActor || !WorldActor->IsCreated())
	{
		return NAME_None;
	}

	const float VoxelSize = FMath::Max(WorldActor->VoxelSize, 1.0f);
	FVector Into = -Normal.GetSafeNormal();
	if (Into.IsNearlyZero())
	{
		Into = FVector(0.0f, 0.0f, -1.0f);
	}

	auto SolidAt = [WorldActor](const FIntVector& Voxel) -> bool
	{
		float Density = 1.0f;
		UVoxelDataTools::GetValue(Density, WorldActor, Voxel);
		return Density <= 0.0f;
	};

	FIntVector Found = FIntVector::ZeroValue;
	bool bFound = false;
	const float Steps[] = { 0.15f, 0.35f, 0.55f, 0.85f };
	for (float Step : Steps)
	{
		const FIntVector Voxel = WorldActor->GlobalToLocal(
			WorldPoint + Into * (VoxelSize * Step),
			EVoxelWorldCoordinatesRounding::RoundToNearest);
		if (SolidAt(Voxel))
		{
			Found = Voxel;
			bFound = true;
			break;
		}
	}
	if (!bFound)
	{
		const FVoxelVector LocalHit = WorldActor->GlobalToLocalFloat(WorldPoint);
		const TVoxelStaticArray<FIntVector, 8> Neighbors = FVoxelUtilities::GetNeighbors(LocalHit);
		float BestDistSq = TNumericLimits<float>::Max();
		TSet<FIntVector> Seen;
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const FIntVector Voxel = Neighbors[Index];
			if (Seen.Contains(Voxel))
			{
				continue;
			}
			Seen.Add(Voxel);
			if (!SolidAt(Voxel))
			{
				continue;
			}
			const float DistSq = (FVector(Voxel) - LocalHit.ToFloat()).SizeSquared();
			if (!bFound || DistSq < BestDistSq)
			{
				bFound = true;
				BestDistSq = DistSq;
				Found = Voxel;
			}
		}
	}
	if (!bFound)
	{
		return NAME_None;
	}

	FVoxelMaterial Material;
	UVoxelDataTools::GetMaterial(Material, WorldActor, Found);
	int32 Index = 0;
	if (WorldActor->MaterialConfig == EVoxelMaterialConfig::MultiIndex)
	{
		Index = AstrosolMining::DominantMultiIndex(Material);
	}
	else if (WorldActor->MaterialConfig == EVoxelMaterialConfig::SingleIndex)
	{
		Index = Material.GetSingleIndex();
	}
	else if (AstrosolMining::ColorLooksLikeIce(Material.GetColor()))
	{
		Index = 1;
	}
	else if (Found.Z <= 0)
	{
		Index = AstrosolMining::BedrockMaterialIndex;
	}
	return AstrosolMining::KeyForMaterialIndex(Index);
}

FString UAstrosolMiningComponent::DescribeAim() const
{
	if (!bHasAim)
	{
		return FString();
	}
	if (bAimingRock)
	{
		const TCHAR* Kind = AimedRock.bBoulder ? TEXT("boulder") : TEXT("rock");
		return FString::Printf(
			TEXT("%s id %d uncovered %.0f%%"),
			Kind,
			AimedRock.Id,
			AimedRock.Uncovered * 100.0f);
	}
	if (bAimingCube)
	{
		return FString::Printf(TEXT("building cube %s"), AstrosolItems::DisplayName(AimMaterial));
	}
	if (bAimingMeteor)
	{
		return FString::Printf(TEXT("%s piece %d"), AimedMeteor.bChunk ? TEXT("meteor chunk") : TEXT("meteor"), AimedMeteor.Piece);
	}

	const FName Key = AstrosolMining::KeyForMaterialIndex(CurrentMineMaterialIndex());
	const EAstrosolItemId Id = AimMaterial != EAstrosolItemId::None
		? AimMaterial
		: AstrosolItems::ItemIdFromKey(Key);
	const TCHAR* Name = AstrosolItems::DisplayName(Id);
	if (Name && Name[0] != 0)
	{
		return FString::Printf(TEXT("%s (%s) voxel %d %d %d"), Name, *Key.ToString(), AimVoxel.X, AimVoxel.Y, AimVoxel.Z);
	}
	if (!Key.IsNone())
	{
		return FString::Printf(TEXT("%s voxel %d %d %d"), *Key.ToString(), AimVoxel.X, AimVoxel.Y, AimVoxel.Z);
	}
	return FString::Printf(TEXT("voxel %d %d %d"), AimVoxel.X, AimVoxel.Y, AimVoxel.Z);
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
	if (!VoxelWorld)
	{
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
	if (!VoxelWorld)
	{
		return;
	}

	if (VoxelWorld->IsCreated())
	{
		ApplyVoxelPlaySettings();
	}
}

// PROTECTED FIX: no chunk dithering. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Chunk dithering made a mined hole fade in over a second or two. Keep it off.
// Visible-chunk collisions stay off so collision stays on the short box around the player.
// Game mode writes the same values before the world is created, so this path normally does
// not recreate the renderer.
void UAstrosolMiningComponent::ApplyVoxelPlaySettings()
{
	if (bAppliedVoxelPlaySettings || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		return;
	}

	const bool bNeedRenderRecreate = VoxelWorld->bDitherChunks;
	const bool bNeedCollisionLodUpdate =
		VoxelWorld->bComputeVisibleChunksCollisions || VoxelWorld->VisibleChunksCollisionsMaxLOD != 0;
	VoxelWorld->bDitherChunks = false;
	VoxelWorld->bComputeVisibleChunksCollisions = false;
	VoxelWorld->VisibleChunksCollisionsMaxLOD = 0;
	if (bNeedRenderRecreate)
	{
		UVoxelBlueprintLibrary::RecreateRender(VoxelWorld);
	}
	else if (bNeedCollisionLodUpdate)
	{
		UVoxelBlueprintLibrary::ApplyLODSettings(VoxelWorld);
	}
	bAppliedVoxelPlaySettings = true;
}

// PROTECTED FIX: remesh only edited voxels. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// A wider box rebuilds neighboring 32 m chunks that the edit never touched. Keep these
// bounds tight around the voxels that actually changed.
FVoxelIntBox UAstrosolMiningComponent::MineRemeshBounds(const FVoxelIntBox& EditedBounds, const FIntVector& AimedVoxel) const
{
	FVoxelIntBox EditBox = EditedBounds.IsValid()
		? EditedBounds
		: FVoxelIntBox(AimedVoxel, AimedVoxel + FIntVector(1, 1, 1));
	EditBox = EditBox + FVoxelIntBox(AimedVoxel, AimedVoxel + FIntVector(1, 1, 1));

	// EditedBounds is the box of voxels RemoveSphere actually modified.
	// UpdateBounds still extends this box by 2 voxels for normals. That includes a
	// neighbor 32 m chunk only when the edit sits within 2 voxels of that edge.
	return EditBox;
}

// PROTECTED FIX: spike in the middle of a 2x2 dig. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Digging a 2x2 across the flat sides of the diamond-shaped holes left a thin spike
// reaching up to the old ground height. Keep this trim limited to a voxel with mined holes
// on all four sides, and only lower its tip. Do not widen it: an earlier reshape that
// covered any voxel between two holes collapsed up to six neighbors at once, which looked
// like extra voxels being mined. Never open the middle voxel here.
// Four holes dug diagonally to each other leave one solid voxel in the middle.
// Its sides are cut close while its tip stays at the old surface, which draws a
// thin spike. Raising the density of the open voxel past that tip lowers the tip
// to the same distance as the sides. The middle voxel stays solid and mineable.
void UAstrosolMiningComponent::TrimSurroundedMineSpikes(FVoxelIntBox& EditedBounds, const FIntVector& AimedVoxel)
{
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining spike trim"),
			TEXT("UAstrosolMiningComponent::TrimSurroundedMineSpikes"),
			TEXT("Voxel world is missing, so a spike beside the mined voxel cannot be trimmed"));
		return;
	}

	FVoxelData& Data = VoxelWorld->GetData();

	auto ReadDensity = [this, &Data](const FIntVector& Voxel, float& OutDensity) -> bool
	{
		OutDensity = 1.0f;
		if (!Data.IsInWorld(Voxel))
		{
			return false;
		}
		UVoxelDataTools::GetValue(OutDensity, VoxelWorld, Voxel);
		return true;
	};
	auto IsSolid = [&ReadDensity](const FIntVector& Voxel) -> bool
	{
		float Density = 1.0f;
		return ReadDensity(Voxel, Density) && Density <= 0.0f;
	};
	auto IsMined = [&ReadDensity, &Data](const FIntVector& Voxel, float& OutDensity) -> bool
	{
		return ReadDensity(Voxel, OutDensity)
			&& OutDensity > 0.0f
			&& Data.Generator->GetValue(
				static_cast<v_flt>(Voxel.X),
				static_cast<v_flt>(Voxel.Y),
				static_cast<v_flt>(Voxel.Z),
				0,
				FVoxelItemStack::Empty) <= 0.0f;
	};
	auto AreParallel = [](const FIntVector& A, const FIntVector& B) -> bool
	{
		return A.X * B.X + A.Y * B.Y + A.Z * B.Z != 0;
	};

	for (const FIntVector& ToMiddle : AstrosolMining::MineAxisDirs)
	{
		const FIntVector Middle = AimedVoxel + ToMiddle;
		float AcrossDensity = 0.0f;
		if (!IsSolid(Middle) || !IsMined(Middle + ToMiddle, AcrossDensity))
		{
			continue;
		}

		for (const FIntVector& ToTip : AstrosolMining::MineAxisDirs)
		{
			if (AreParallel(ToTip, ToMiddle))
			{
				continue;
			}
			const FIntVector Tip = Middle + ToTip;
			float TipDensity = 0.0f;
			if (!ReadDensity(Tip, TipDensity) || TipDensity <= 0.0f || !IsSolid(Middle - ToTip))
			{
				continue;
			}

			bool bSurrounded = true;
			float SideDensity = TNumericLimits<float>::Max();
			for (const FIntVector& Side : AstrosolMining::MineAxisDirs)
			{
				if (AreParallel(Side, ToTip))
				{
					continue;
				}
				float Density = 0.0f;
				if (!IsMined(Middle + Side, Density))
				{
					bSurrounded = false;
					break;
				}
				SideDensity = FMath::Min(SideDensity, Density);
			}
			if (!bSurrounded
				|| TipDensity >= SideDensity
				|| MaterialIndexAt(Middle) == AstrosolMining::BedrockMaterialIndex)
			{
				continue;
			}

			const FVoxelIntBox TipBounds(Tip, Tip + FIntVector(1, 1, 1));
			FVoxelValue Written;
			{
				FVoxelWriteScopeLock Lock(Data, TipBounds, TEXT("AstrosolMining spike trim"));
				const FVoxelValue Target(SideDensity);
				Data.SetValue(Tip, Target);
				Written = Data.GetValue(Tip, 0);
			}
			if (Written != FVoxelValue(SideDensity))
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining spike trim"),
					TEXT("UAstrosolMiningComponent::TrimSurroundedMineSpikes"),
					FString::Printf(
						TEXT("Open voxel (%d, %d, %d) kept density %.3f after a write of %.3f, so the spike below it may stay"),
						Tip.X,
						Tip.Y,
						Tip.Z,
						Written.ToFloat(),
						SideDensity));
			}
			AstrosolMining::MergeMineEditedBounds(EditedBounds, TipBounds);
		}
	}
}

// PROTECTED FIX: old ground stays until the remesh lands. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// The frame must not wait for the remesh; waiting froze play for a second or two on each
// break. Do not add a temporary hole mesh or a clip circle (MPC_MineHoles). Both were
// tried several times and showed a black circle or a see-through flash. Do not cancel
// other voxel jobs or rewrite pool priorities on a break; game mode owns those priorities.
// If no chunk remeshes, the old floor stays.
void UAstrosolMiningComponent::RequestMineRemesh(const FVoxelIntBox& EditedBounds, const FIntVector& AimedVoxel)
{
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining remesh"),
			TEXT("UAstrosolMiningComponent::RequestMineRemesh"),
			TEXT("Voxel world is missing, so the edited chunks cannot remesh"));
		return;
	}

	const FVoxelIntBox RemeshBounds = MineRemeshBounds(EditedBounds, AimedVoxel);
	if (!RemeshBounds.IsValid())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining remesh"),
			TEXT("UAstrosolMiningComponent::RequestMineRemesh"),
			TEXT("Edited voxel bounds are invalid, so the edited chunks cannot remesh"));
		return;
	}

	HoldStreamingForMineRemesh();
	const double RemeshStartSeconds = FPlatformTime::Seconds();
	TWeakObjectPtr<UAstrosolMiningComponent> WeakThis(this);
	const int32 ChunksToUpdate = VoxelWorld->GetLODManager().UpdateBounds_OnAllFinished(
		RemeshBounds,
		FSimpleDelegate::CreateLambda([WeakThis, RemeshStartSeconds]()
		{
			UAstrosolMiningComponent* Mining = WeakThis.Get();
			if (!Mining)
			{
				return;
			}
			const float ElapsedMs = static_cast<float>((FPlatformTime::Seconds() - RemeshStartSeconds) * 1000.0);
			if (ElapsedMs > AstrosolMining::MineHoleVisibleTargetMs && !Mining->bLoggedLateMineRemesh)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining remesh"),
					TEXT("UAstrosolMiningComponent::RequestMineRemesh"),
					FString::Printf(
						TEXT("Edited visible chunks finished remeshing in %.1f ms, later than the 40 ms hole target; the Voxel renderer applies each finished mesh on its own tick and the frame did not wait"),
						ElapsedMs));
				Mining->bLoggedLateMineRemesh = true;
			}
			Mining->ResumeStreamingAfterMineRemesh();
		}));
	if (ChunksToUpdate <= 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining remesh"),
			TEXT("UAstrosolMiningComponent::RequestMineRemesh"),
			TEXT("Edited bounds reported no chunks to remesh, so the old floor stays until a later chunk mesh lands"));
	}
}

// PROTECTED FIX: edited chunk remeshes first. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Queued LOD work is held until the edited chunks are on screen, so a mined hole is not
// stuck behind distant streaming. Every hold must be released in
// ResumeStreamingAfterMineRemesh or EndPlay, or terrain streaming stays frozen.
void UAstrosolMiningComponent::HoldStreamingForMineRemesh()
{
	++PendingMineRemeshHolds;
	if (bLodFrozenForMineRemesh)
	{
		return;
	}

	IConsoleVariable* FreezeLods = IConsoleManager::Get().FindConsoleVariable(AstrosolMining::FreezeLodsCVarName);
	if (!FreezeLods)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining remesh"),
			TEXT("UAstrosolMiningComponent::HoldStreamingForMineRemesh"),
			TEXT("voxel.lod.FreezeLODs was not found, so queued LOD work cannot be held behind the edited-chunk remesh"));
		return;
	}

	FreezeLods->Set(1, ECVF_SetByCode);
	bLodFrozenForMineRemesh = true;
}

void UAstrosolMiningComponent::ResumeStreamingAfterMineRemesh()
{
	PendingMineRemeshHolds = FMath::Max(0, PendingMineRemeshHolds - 1);
	if (PendingMineRemeshHolds > 0 || !bLodFrozenForMineRemesh)
	{
		return;
	}

	IConsoleVariable* FreezeLods = IConsoleManager::Get().FindConsoleVariable(AstrosolMining::FreezeLodsCVarName);
	if (!FreezeLods)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining remesh"),
			TEXT("UAstrosolMiningComponent::ResumeStreamingAfterMineRemesh"),
			TEXT("voxel.lod.FreezeLODs was not found, so streaming LOD work cannot resume after the edited-chunk remesh"));
		bLodFrozenForMineRemesh = false;
		return;
	}

	FreezeLods->Set(0, ECVF_SetByCode);
	bLodFrozenForMineRemesh = false;
	if (VoxelWorld && VoxelWorld->IsCreated())
	{
		VoxelWorld->GetLODManager().ForceLODsUpdate();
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
	}

	if (!Muzzle)
	{
		Muzzle = NewObject<USceneComponent>(OwnerCharacter, TEXT("MatterConverterMuzzle"));
		if (Muzzle)
		{
			Muzzle->SetupAttachment(ConverterRoot);
			Muzzle->RegisterComponent();
			FVector MuzzleLocal = AstrosolMining::ConverterFallbackMuzzle;
			TArray<USceneComponent*> ChildComponents;
			ConverterRoot->GetChildrenComponents(false, ChildComponents);
			bool bFoundBore = false;
			for (USceneComponent* Child : ChildComponents)
			{
				UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
				if (Part && Part->GetStaticMesh() && Part->GetStaticMesh()->GetName() == TEXT("SM_Bore"))
				{
					// The beam leaves from the front face of the glowing bore.
					const FBoxSphereBounds Bore = Part->GetStaticMesh()->GetBounds();
					MuzzleLocal = Bore.Origin + FVector(Bore.BoxExtent.X, 0.0, 0.0);
					bFoundBore = true;
					break;
				}
			}
			if (!bFoundBore)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining converter muzzle"),
					TEXT("UAstrosolMiningComponent::EnsureConverter"),
					TEXT("SM_Bore was missing, so the beam starts from a fallback muzzle offset"));
			}
			Muzzle->SetRelativeLocation(MuzzleLocal);
			if (UAstrosolSuitComponent* Suit = OwnerCharacter->GetSuit())
			{
				Suit->SetConverterMuzzle(MuzzleLocal);
			}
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

	if (!Beam && !bBeamTried)
	{
		bBeamTried = true;
		Beam = UAstrosolConverterBeam::Create(OwnerCharacter);
	}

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
}

bool UAstrosolMiningComponent::ConverterCanEdit() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	const UAstrosolSuitComponent* Suit = OwnerCharacter ? OwnerCharacter->GetSuit() : nullptr;
	if (Suit && !Suit->CanHoldConverter())
	{
		return false;
	}
	if (OwnerCharacter && OwnerCharacter->IsInDropPod())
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

int32 UAstrosolMiningComponent::MaterialIndexAt(const FIntVector& Voxel) const
{
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return 0;
	}

	FVoxelMaterial Material;
	UVoxelDataTools::GetMaterial(Material, VoxelWorld, Voxel);
	const EVoxelMaterialConfig Config = VoxelWorld->MaterialConfig;
	if (Config == EVoxelMaterialConfig::MultiIndex)
	{
		return AstrosolMining::DominantMultiIndex(Material);
	}
	if (Config == EVoxelMaterialConfig::SingleIndex)
	{
		return Material.GetSingleIndex();
	}

	if (AstrosolMining::ColorLooksLikeIce(Material.GetColor()))
	{
		return 1;
	}
	if (Voxel.Z <= 0)
	{
		return AstrosolMining::BedrockMaterialIndex;
	}
	return 0;
}

EAstrosolItemId UAstrosolMiningComponent::RockDropItem() const
{
	if (CachedRockDrop != EAstrosolItemId::None)
	{
		return CachedRockDrop;
	}
	EAstrosolItemId& Cached = CachedRockDrop;

	const FString Id = AstrosolGameConfig::GetString(TEXT("rocks_drop_item"), TEXT("rock"));
	Cached = AstrosolMining::ResolveItemKey(Id);
	if (Cached == EAstrosolItemId::None)
	{
		static bool bLoggedMissingRockDrop = false;
		if (!bLoggedMissingRockDrop)
		{
			bLoggedMissingRockDrop = true;
			AstrosolLogFailure(
				TEXT("AstrosolMining rock drop"),
				TEXT("UAstrosolMiningComponent::RockDropItem"),
				FString::Printf(TEXT("rocks_drop_item '%s' did not resolve to a content item"), *Id));
		}
		return EAstrosolItemId::None;
	}
	return Cached;
}

float UAstrosolMiningComponent::ConverterScale() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	const EAstrosolItemId ToolId = Inventory ? Inventory->GetConverterSlot() : EAstrosolItemId::None;
	return AstrosolItems::ConverterMultiplier(ToolId);
}

float UAstrosolMiningComponent::InstantMineGapSeconds() const
{
	const float Gap = AstrosolGameConfig::GetFloat(TEXT("debug_instant_mine_gap"), 0.1f);
	if (!FMath::IsFinite(Gap) || Gap < 0.0f)
	{
		return 0.1f;
	}
	return Gap;
}

int32 UAstrosolMiningComponent::CurrentMineMaterialIndex() const
{
	if (!VoxelWorld || !VoxelWorld->IsCreated() || !bHasAim || bAimingRock)
	{
		return 0;
	}
	return MaterialIndexAt(AimVoxel);
}

bool UAstrosolMiningComponent::AimedVoxelIsBedrock() const
{
	return bHasAim && !bAimingRock && AstrosolMining::IndexIsBedrock(CurrentMineMaterialIndex());
}

bool UAstrosolMiningComponent::AimedVoxelIsOpen(const FIntVector& Voxel, float& OutDensity) const
{
	OutDensity = 1.0f;
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return false;
	}
	UVoxelDataTools::GetValue(OutDensity, VoxelWorld, Voxel);
	return OutDensity > 0.0f;
}

bool UAstrosolMiningComponent::AimedVoxelIsSolid(const FIntVector& Voxel) const
{
	float Density = 1.0f;
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return false;
	}
	UVoxelDataTools::GetValue(Density, VoxelWorld, Voxel);
	return Density <= 0.0f;
}

// PROTECTED FIX: aim picks a solid voxel. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// An earlier version stepped half a voxel into the surface, which could pick an open
// neighbor and refuse the break. Keep choosing the nearest solid voxel around the hit.
bool UAstrosolMiningComponent::ResolveAimedSolidVoxel(const FVector& HitPoint, const FVector& LookDir, FIntVector& OutVoxel) const
{
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return false;
	}

	const FVoxelVector LocalHit = VoxelWorld->GlobalToLocalFloat(HitPoint);
	const TVoxelStaticArray<FIntVector, 8> Neighbors = FVoxelUtilities::GetNeighbors(LocalHit);
	bool bFound = false;
	float BestDistSq = TNumericLimits<float>::Max();
	FIntVector BestVoxel = FIntVector::ZeroValue;
	TSet<FIntVector> Seen;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const FIntVector Voxel = Neighbors[Index];
		if (Seen.Contains(Voxel))
		{
			continue;
		}
		Seen.Add(Voxel);
		if (!AimedVoxelIsSolid(Voxel))
		{
			continue;
		}
		const float DistSq = (FVector(Voxel) - LocalHit.ToFloat()).SizeSquared();
		if (!bFound || DistSq < BestDistSq)
		{
			bFound = true;
			BestDistSq = DistSq;
			BestVoxel = Voxel;
		}
	}
	if (bFound)
	{
		OutVoxel = BestVoxel;
		return true;
	}

	const float VoxelSize = FMath::Max(VoxelWorld->VoxelSize, 1.0f);
	const FVector Dir = LookDir.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		return false;
	}
	const float StepCm = FMath::Max(2.0f, VoxelSize / 16.0f);
	for (int32 Step = 1; Step <= 24; ++Step)
	{
		const FIntVector Voxel = VoxelWorld->GlobalToLocal(
			HitPoint + Dir * (static_cast<float>(Step) * StepCm),
			EVoxelWorldCoordinatesRounding::RoundToNearest);
		if (AimedVoxelIsSolid(Voxel))
		{
			OutVoxel = Voxel;
			return true;
		}
	}
	return false;
}

// PROTECTED FIX: dig is centered on the aimed voxel. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// The 80 cm sphere opens exactly one voxel only while it is centered on that voxel.
// Centering it on the hit point can open several voxels or none.
FVector UAstrosolMiningComponent::MineEditCenter() const
{
	if (VoxelWorld && VoxelWorld->IsCreated())
	{
		return VoxelWorld->LocalToGlobal(AimVoxel);
	}
	return AimPoint;
}

bool UAstrosolMiningComponent::EditSphereTouchesBedrock(const FVector& WorldCenter) const
{
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return false;
	}

	const float VoxelSize = FMath::Max(VoxelWorld->VoxelSize, 1.0f);
	const int32 RadiusVoxels = FMath::Max(1, FMath::CeilToInt(AstrosolItems::MineEditRadiusCm / VoxelSize));
	const FIntVector Center = VoxelWorld->GlobalToLocal(WorldCenter, EVoxelWorldCoordinatesRounding::RoundToNearest);
	for (int32 Z = Center.Z - RadiusVoxels; Z <= Center.Z + RadiusVoxels; ++Z)
	{
		for (int32 Y = Center.Y - RadiusVoxels; Y <= Center.Y + RadiusVoxels; ++Y)
		{
			for (int32 X = Center.X - RadiusVoxels; X <= Center.X + RadiusVoxels; ++X)
			{
				const FIntVector Voxel(X, Y, Z);
				if (FVector(static_cast<float>(X - Center.X), static_cast<float>(Y - Center.Y), static_cast<float>(Z - Center.Z)).Size() > static_cast<float>(RadiusVoxels) + 0.01f)
				{
					continue;
				}
				float Value = 1.0f;
				UVoxelDataTools::GetValue(Value, VoxelWorld, Voxel);
				if (Value >= 0.0f)
				{
					continue;
				}
				if (AstrosolMining::IndexIsBedrock(MaterialIndexAt(Voxel)))
				{
					return true;
				}
			}
		}
	}
	return false;
}

EAstrosolItemId UAstrosolMiningComponent::CurrentMineMaterial() const
{
	if (bAimingRock)
	{
		return AimedRock.bBoulder ? EAstrosolItemId::None : AimedRock.DropId;
	}
	if (!VoxelWorld || !VoxelWorld->IsCreated() || !bHasAim)
	{
		return EAstrosolItemId::None;
	}

	const int32 Index = CurrentMineMaterialIndex();
	const FName Key = AstrosolMining::KeyForMaterialIndex(Index);
	if (Key.IsNone())
	{
		return EAstrosolItemId::None;
	}
	return AstrosolItems::ItemIdFromKey(Key);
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
	Suit->ApplyConverterArmAim(DeltaTime, CrosshairPoint(), bConverterVisible && ConverterCanEdit());
}

void UAstrosolMiningComponent::UpdateAim()
{
	const bool bWasAimingRock = bAimingRock;
	const int32 PreviousRockId = AimedRock.Id;
	const bool bHadAim = bHasAim;
	bHasAim = false;
	bAimingRock = false;
	bAimingCube = false;
	bAimingMeteor = false;
	AimedRock = FAstrosolRockInfo();
	AimedCube.Reset();
	AimedMeteor = FAstrosolMeteorTarget();
	AimMaterial = EAstrosolItemId::None;
	AAstrosolCharacter* OwnerCharacter = Character();
	UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	UWorld* World = GetWorld();
	if (!OwnerCharacter || !Camera || !World)
	{
		if (bWasAimingRock || bHadAim)
		{
			MineProgress = 0.0f;
		}
		return;
	}

	CacheVoxelWorld();
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * AstrosolItems::MineReachCmFromConfig();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolMineAim), true, OwnerCharacter);
	Params.bTraceComplex = true;
	TArray<FHitResult> Hits;
	World->LineTraceMultiByChannel(Hits, Start, End, ECC_Visibility, Params);
	if (Hits.Num() == 0)
	{
		World->LineTraceMultiByChannel(Hits, Start, End, ECC_WorldStatic, Params);
	}
	if (Hits.Num() == 0)
	{
		bLoggedBedrockRefuse = false;
		if (bLoggedBuriedRockRefuse)
		{
			if (UAstrosolHudWidget* Hud = HudWidget())
			{
				Hud->SetGroxNotice(FString());
			}
		}
		bLoggedBuriedRockRefuse = false;
		if (bWasAimingRock)
		{
			MineProgress = 0.0f;
		}
		return;
	}
	Hits.Sort([](const FHitResult& A, const FHitResult& B) { return A.Distance < B.Distance; });

	FHitResult Hit = Hits[0];
	const float FirstDistance = Hit.Distance;
	UAstrosolRockField* AimRocks = UAstrosolRockField::Get(World);
	UAstrosolMeteorField* AimMeteors = UAstrosolMeteorField::Get(World);
	for (const FHitResult& Candidate : Hits)
	{
		if (Candidate.Distance > FirstDistance + 100.0f)
		{
			break;
		}
		FAstrosolRockInfo CandidateRock;
		if ((AimRocks && AimRocks->FindRock(Candidate, CandidateRock))
			|| (AimMeteors && AimMeteors->IsTarget(Candidate)))
		{
			Hit = Candidate;
			break;
		}
	}
	if (AimMeteors && Hit.GetActor() && Hit.GetActor() == VoxelWorld)
	{
		// Crater ground can lie a little over a meteor's skin. The meteor wins when it is right behind.
		FCollisionQueryParams Behind = Params;
		Behind.AddIgnoredActor(Hit.GetActor());
		FHitResult MeteorHit;
		const FVector Limit = Start + (End - Start).GetSafeNormal() * (Hit.Distance + 30.0f);
		if (World->LineTraceSingleByChannel(MeteorHit, Start, Limit, ECC_Visibility, Behind) && AimMeteors->IsTarget(MeteorHit))
		{
			Hit = MeteorHit;
		}
	}

	if (UAstrosolRockField* RockField = UAstrosolRockField::Get(World))
	{
		FAstrosolRockInfo RockInfo;
		if (RockField->FindRock(Hit, RockInfo))
		{
			bHasAim = true;
			bAimingRock = true;
			AimedRock = RockInfo;
			AimPoint = Hit.ImpactPoint;
			AimNormal = Hit.ImpactNormal.GetSafeNormal();
			AimVoxel = FIntVector::ZeroValue;
			AimMaterial = RockInfo.bBoulder ? EAstrosolItemId::None : RockInfo.DropId;
			if (!bWasAimingRock || PreviousRockId != RockInfo.Id)
			{
				MineProgress = 0.0f;
			}
			bLoggedBedrockRefuse = false;
			bLoggedOpenRefuse = false;
			if (RockInfo.CanMine() || (bWasAimingRock && PreviousRockId != RockInfo.Id))
			{
				if (bLoggedBuriedRockRefuse)
				{
					if (UAstrosolHudWidget* Hud = HudWidget())
					{
						Hud->SetGroxNotice(FString());
					}
				}
				bLoggedBuriedRockRefuse = false;
			}
			return;
		}
	}

	if (bWasAimingRock)
	{
		MineProgress = 0.0f;
		if (bLoggedBuriedRockRefuse)
		{
			if (UAstrosolHudWidget* Hud = HudWidget())
			{
				Hud->SetGroxNotice(FString());
			}
		}
		bLoggedBuriedRockRefuse = false;
	}

	if (UAstrosolMeteorField* Meteors = UAstrosolMeteorField::Get(World))
	{
		// Only a mine in progress holds on to its piece. Otherwise the aim is exact.
		const FAstrosolMeteorTarget Target = Meteors->FindTarget(Hit, MineProgress > 0.0f ? MinedMeteor : FAstrosolMeteorTarget());
		if (Target.IsValid())
		{
			bHasAim = true;
			bAimingMeteor = true;
			AimedMeteor = Target;
			AimPoint = Hit.ImpactPoint;
			AimNormal = Hit.ImpactNormal.GetSafeNormal();
			AimVoxel = FIntVector::ZeroValue;
			AimMaterial = Meteors->DropId(Target);
			return;
		}
	}

	if (AAstrosolBuildCube* Cube = Cast<AAstrosolBuildCube>(Hit.GetActor()))
	{
		bHasAim = true;
		bAimingCube = true;
		AimedCube = Cube;
		AimPoint = Hit.ImpactPoint;
		AimNormal = Hit.ImpactNormal.GetSafeNormal();
		AimVoxel = FIntVector::ZeroValue;
		AimMaterial = Cube->GetItemId();
		return;
	}

	if (Cast<AAstrosolDropPod>(Hit.GetActor()))
	{
		// The drop pod and its hatch cannot be mined or built against.
		if (bHadAim)
		{
			MineProgress = 0.0f;
		}
		return;
	}

	bHasAim = true;
	AimPoint = Hit.ImpactPoint;
	AimNormal = Hit.ImpactNormal.GetSafeNormal();
	if (VoxelWorld && VoxelWorld->IsCreated())
	{
		if (!ResolveAimedSolidVoxel(Hit.ImpactPoint, Camera->GetForwardVector(), AimVoxel))
		{
			bHasAim = false;
			if (!bLoggedAimMiss)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining aim"),
					TEXT("UAstrosolMiningComponent::UpdateAim"),
					TEXT("Crosshair hit terrain, but no solid voxel sat under that hit"));
				bLoggedAimMiss = true;
			}
			return;
		}
		bLoggedAimMiss = false;
	}
	AimMaterial = CurrentMineMaterial();
	if (!AimedVoxelIsBedrock())
	{
		bLoggedBedrockRefuse = false;
	}
	float AimedDensity = 1.0f;
	if (!AimedVoxelIsOpen(AimVoxel, AimedDensity))
	{
		bLoggedOpenRefuse = false;
	}
}

void UAstrosolMiningComponent::AdvanceMine(float DeltaTime)
{
	// Progress belongs to one block or one rock. Moving to another starts over.
	const int32 RockId = bAimingRock ? AimedRock.Id : INDEX_NONE;
	if (bMinedRock != bAimingRock || MinedRockId != RockId || (!bAimingRock && MinedVoxel != AimVoxel)
		|| !MinedMeteor.SameAs(AimedMeteor))
	{
		MineProgress = 0.0f;
		bMinedRock = bAimingRock;
		MinedRockId = RockId;
		MinedVoxel = AimVoxel;
	}
	MinedMeteor = AimedMeteor;

	if (bAimingRock)
	{
		AdvanceRockMine(DeltaTime);
		return;
	}

	if (!bHasAim || !ConverterCanEdit() || SelectedConsumableBlocksMining())
	{
		MineProgress = 0.0f;
		return;
	}

	if (bAimingMeteor)
	{
		const UAstrosolMeteorField* Meteors = UAstrosolMeteorField::Get(this);
		const float Need = !Meteors ? 0.0f
			: (AstrosolDevFlags::InstantMine() ? FMath::Max(InstantMineGapSeconds(), 0.05f) : Meteors->MineSeconds(AimedMeteor) * ConverterScale());
		if (Need <= 0.0f)
		{
			MineProgress = 0.0f;
			return;
		}
		MineProgress += DeltaTime;
		if (MineProgress >= Need)
		{
			if (!Meteors->IsReady(AimedMeteor))
			{
				// The pieces are still being cut. Hold the finished bar for that moment.
				MineProgress = Need;
				return;
			}
			if (FinishMine())
			{
				MineProgress = 0.0f;
			}
			else
			{
				MineProgress = Need;
			}
		}
		return;
	}

	if (bAimingCube)
	{
		const float Need = AstrosolGameConfig::GetFloat(TEXT("cube_mine_seconds"), 2.0f) * ConverterScale();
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
		return;
	}

	float AimedDensity = 1.0f;
	if (AimedVoxelIsOpen(AimVoxel, AimedDensity))
	{
		MineProgress = 0.0f;
		return;
	}

	if (AimedVoxelIsBedrock())
	{
		MineProgress = 0.0f;
		if (!bLoggedBedrockRefuse)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining bedrock"),
				TEXT("UAstrosolMiningComponent::AdvanceMine"),
				TEXT("Bedrock cannot be mined, so the break was refused"));
			bLoggedBedrockRefuse = true;
		}
		return;
	}

	const float Need = AstrosolItems::MineSeconds(AimMaterial) * ConverterScale();
	if (Need <= 0.0f)
	{
		MineProgress = 0.0f;
		return;
	}

	if (AstrosolDevFlags::InstantMine())
	{
		if (InstantMineGapWait > 0.0f)
		{
			InstantMineGapWait = FMath::Max(0.0f, InstantMineGapWait - DeltaTime);
			return;
		}
		const FVector EditedAt = MineEditCenter();
		// A refused break waits too, so holding the button does not retry every frame.
		InstantMineGapWait = FMath::Max(InstantMineGapSeconds(), 0.05f);
		if (FinishMine())
		{
			MineProgress = 0.0f;
			InstantMineGapWait = InstantMineGapSeconds();
			NotifyTerrainEditedAt(EditedAt);
		}
		return;
	}

	MineProgress += DeltaTime;
	if (MineProgress >= Need)
	{
		const FVector EditedAt = MineEditCenter();
		if (FinishMine())
		{
			MineProgress = 0.0f;
			NotifyTerrainEditedAt(EditedAt);
		}
		else
		{
			MineProgress = Need;
		}
	}
}

void UAstrosolMiningComponent::AdvanceRockMine(float DeltaTime)
{
	if (!bHasAim || !bAimingRock || !ConverterCanEdit() || SelectedConsumableBlocksMining())
	{
		MineProgress = 0.0f;
		return;
	}

	if (!AimedRock.CanMine())
	{
		MineProgress = 0.0f;
		if (!bLoggedBuriedRockRefuse)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining buried rock"),
				TEXT("UAstrosolMiningComponent::AdvanceRockMine"),
				FString::Printf(
					TEXT("Boulder %d is %.0f%% uncovered and needs %.0f%%, so the break was refused"),
					AimedRock.Id,
					AimedRock.Uncovered * 100.0f,
					AimedRock.UncoveredNeeded * 100.0f));
			if (UAstrosolHudWidget* Hud = HudWidget())
			{
				const int32 BuriedPct = FMath::RoundToInt((1.0f - AimedRock.Uncovered) * 100.0f);
				const int32 CoveredLimitPct = FMath::RoundToInt((1.0f - AimedRock.UncoveredNeeded) * 100.0f);
				Hud->SetGroxNotice(FString::Printf(
					TEXT("This boulder is %d%% buried. Reduce it to at most %d%% covered and you will be able to mine it."),
					BuriedPct,
					CoveredLimitPct));
			}
			bLoggedBuriedRockRefuse = true;
		}
		return;
	}
	if (bLoggedBuriedRockRefuse)
	{
		if (UAstrosolHudWidget* Hud = HudWidget())
		{
			Hud->SetGroxNotice(FString());
		}
	}
	bLoggedBuriedRockRefuse = false;

	const float Need = AimedRock.MineSeconds * ConverterScale();
	if (Need <= 0.0f)
	{
		MineProgress = 0.0f;
		return;
	}

	if (AstrosolDevFlags::InstantMine())
	{
		if (InstantMineGapWait > 0.0f)
		{
			InstantMineGapWait = FMath::Max(0.0f, InstantMineGapWait - DeltaTime);
			return;
		}
		InstantMineGapWait = FMath::Max(InstantMineGapSeconds(), 0.05f);
		if (FinishRockMine())
		{
			MineProgress = 0.0f;
			InstantMineGapWait = InstantMineGapSeconds();
		}
		return;
	}

	MineProgress += DeltaTime;
	if (MineProgress >= Need)
	{
		if (FinishRockMine())
		{
			MineProgress = 0.0f;
		}
		else
		{
			MineProgress = Need;
		}
	}
}

bool UAstrosolMiningComponent::FinishRockMine()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	UAstrosolRockField* RockField = UAstrosolRockField::Get(this);
	if (!Inventory || !Survival || !RockField)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining rock break"),
			TEXT("UAstrosolMiningComponent::FinishRockMine"),
			TEXT("Inventory, survival, or rock field is missing"));
		return false;
	}

	const EAstrosolItemId DropId = AimedRock.DropId != EAstrosolItemId::None ? AimedRock.DropId : RockDropItem();
	if (!AimedRock.bBoulder && (DropId == EAstrosolItemId::None || !Inventory->CanAddItem(DropId, 1)))
	{
		if (!bLoggedRockBackpackRefuse)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining rock backpack full"),
				TEXT("UAstrosolMiningComponent::FinishRockMine"),
				TEXT("Backpack has no room for the mined rock, so the rock stayed"));
			bLoggedRockBackpackRefuse = true;
		}
		return false;
	}
	bLoggedRockBackpackRefuse = false;

	const float Cost = AimedRock.MineSeconds * AstrosolItems::MineEnergyScaleFromConfig();
	if (Survival->GetSuitEnergy() < Cost)
	{
		if (!bLoggedRockEnergyRefuse)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining rock energy"),
				TEXT("UAstrosolMiningComponent::FinishRockMine"),
				TEXT("Suit energy is too low to finish the rock break"));
			bLoggedRockEnergyRefuse = true;
		}
		return false;
	}
	bLoggedRockEnergyRefuse = false;

	if (!RockField->BreakRock(AimedRock.Id))
	{
		if (!bLoggedRockBreakRefuse)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining rock break"),
				TEXT("UAstrosolMiningComponent::FinishRockMine"),
				FString::Printf(TEXT("Rock %d stayed after BreakRock refused the finish"), AimedRock.Id));
			bLoggedRockBreakRefuse = true;
		}
		return false;
	}
	bLoggedRockBreakRefuse = false;

	if (!Survival->ConsumeSuitEnergy(Cost))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining rock spend"),
			TEXT("UAstrosolMiningComponent::FinishRockMine"),
			TEXT("Rock break energy spend failed after the rock was removed"));
	}

	if (!AimedRock.bBoulder && !Inventory->AddItem(DropId, 1))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining rock deposit"),
			TEXT("UAstrosolMiningComponent::FinishRockMine"),
			TEXT("Rock break removed the rock, but the backpack did not take it"));
	}

	UAstrosolSoundBoard::PlayMine(this);
	return true;
}

// PROTECTED FIX: one break removes one voxel. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// A break removes only the voxel under the crosshair and grants one item of that voxel's
// material. Do not add cleanup that removes or collapses other voxels between holes. That
// was tried and threw away ore and ice the player wanted. The thin strip between diagonal
// holes is fixed in the plugin mesher (PluginPatches/VoxelFree/join-diagonal-holes.patch).
bool UAstrosolMiningComponent::FinishMine()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	if (bAimingMeteor)
	{
		UAstrosolMeteorField* Meteors = UAstrosolMeteorField::Get(this);
		const UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
		if (!Survival || !Meteors || !Camera || !Meteors->IsReady(AimedMeteor))
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining meteor break"),
				TEXT("UAstrosolMiningComponent::FinishMine"),
				TEXT("Aimed meteor piece, camera, or survival is missing"));
			return false;
		}
		const float Cost = Meteors->MineSeconds(AimedMeteor) * AstrosolItems::MineEnergyScaleFromConfig();
		if (!Survival->ConsumeSuitEnergy(Cost) && Cost > 0.0f)
		{
			return false;
		}
		if (!Meteors->Mine(AimedMeteor, AimPoint, Camera->GetForwardVector()))
		{
			return false;
		}
		UAstrosolSoundBoard::PlayMine(this);
		return true;
	}
	if (bAimingCube)
	{
		AAstrosolBuildCube* Cube = AimedCube.Get();
		if (!Inventory || !Survival || !Cube)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining cube break"),
				TEXT("UAstrosolMiningComponent::FinishMine"),
				TEXT("Aimed building cube, inventory, or survival is missing"));
			return false;
		}
		const EAstrosolItemId Drop = Cube->GetItemId();
		if (!Inventory->CanAddItem(Drop, 1))
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining cube backpack"),
				TEXT("UAstrosolMiningComponent::FinishMine"),
				TEXT("Backpack has no room for the building cube"));
			return false;
		}
		const float Cost = AstrosolGameConfig::GetFloat(TEXT("cube_mine_seconds"), 2.0f)
			* AstrosolItems::MineEnergyScaleFromConfig();
		if (!Survival->ConsumeSuitEnergy(Cost) && Cost > 0.0f)
		{
			return false;
		}
		Inventory->AddItem(Drop, 1);
		const FIntVector GoneCell = Cube->GetCell();
		const bool bWasPipe = Cube->IsPipe();
		Cube->Destroy();
		if (bWasPipe)
		{
			AAstrosolBuildCube::RefreshPipesAround(GetWorld(), GoneCell);
		}
		UAstrosolSoundBoard::PlayMine(this);
		return true;
	}
	if (!Inventory || !Survival || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining break"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			TEXT("Inventory, survival, or voxel world is missing"));
		return false;
	}

	const FVector EditCenter = MineEditCenter();
	if (AimedVoxelIsBedrock() || EditSphereTouchesBedrock(EditCenter))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining bedrock"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			TEXT("Bedrock cannot be mined, so the break was refused"));
		return false;
	}

	float AimedDensity = 1.0f;
	if (AimedVoxelIsOpen(AimVoxel, AimedDensity))
	{
		if (!bLoggedOpenRefuse)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining break"),
				TEXT("UAstrosolMiningComponent::FinishMine"),
				FString::Printf(
					TEXT("Aimed voxel (%d, %d, %d) is already open at density %.3f, so the break was refused"),
					AimVoxel.X,
					AimVoxel.Y,
					AimVoxel.Z,
					AimedDensity));
			bLoggedOpenRefuse = true;
		}
		return false;
	}

	const FName AimedKey = AstrosolMining::KeyForMaterialIndex(CurrentMineMaterialIndex());
	const EAstrosolItemId YieldId = AstrosolItems::YieldItemId(AimMaterial);
	if (AimedKey.IsNone() || AimMaterial == EAstrosolItemId::None)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining yield"),
			TEXT("UAstrosolMiningComponent::FinishMine"),
			FString::Printf(
				TEXT("Aimed voxel index %d key %s is not in the content registry, so the voxel stayed"),
				CurrentMineMaterialIndex(),
				*AimedKey.ToString()));
		return false;
	}

	// A voxel with an empty yield still breaks and adds nothing to the backpack.
	if (YieldId != EAstrosolItemId::None && !Inventory->CanAddItem(YieldId, 1))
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

	const FIntVector AimedVoxel = AimVoxel;
	TArray<FModifiedVoxelValue> ModifiedValues;
	FVoxelIntBox ToolBounds;
	// PROTECTED FIX: synchronous edit, deferred remesh. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// The edit runs now so the voxel is known to be open before inventory and energy change.
	// bUpdateRender stays false because RequestMineRemesh remeshes the tight bounds itself.
	UVoxelSphereTools::RemoveSphere(
		VoxelWorld,
		EditCenter,
		AstrosolItems::MineEditRadiusCm,
		&ModifiedValues,
		&ToolBounds,
		false,
		true,
		false);
	const FVoxelIntBox EditedBounds = AstrosolMining::MineEditedBoundsFromModifiedValues(ModifiedValues, ToolBounds);
	CompleteMineBreak(AimedVoxel, YieldId, Cost, EditedBounds);
	return true;
}

// PROTECTED FIX: reward only after the voxel opens. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Inventory, energy, and the break sound happen only once the aimed voxel is open. If it
// stays closed, nothing is granted or spent.
void UAstrosolMiningComponent::CompleteMineBreak(FIntVector AimedVoxel, EAstrosolItemId YieldId, float Cost, FVoxelIntBox EditedBounds)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolInventoryComponent* Inventory = OwnerCharacter ? OwnerCharacter->GetInventory() : nullptr;
	UAstrosolSurvivalComponent* Survival = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
	if (!Inventory || !Survival || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining break"),
			TEXT("UAstrosolMiningComponent::CompleteMineBreak"),
			TEXT("Inventory, survival, or voxel world is missing after the sphere edit"));
		return;
	}

	float Density = 1.0f;
	// PROTECTED FIX: backup opens only the aimed voxel. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// The old backup was a second, offset 100 cm sphere that could open several voxels. Keep
	// this a single-voxel write, and release the lock before reading the voxel again.
	if (!AimedVoxelIsOpen(AimedVoxel, Density))
	{
		FVoxelData& Data = VoxelWorld->GetData();
		if (Data.IsInWorld(AimedVoxel))
		{
			const FVoxelIntBox AimedBounds(AimedVoxel, AimedVoxel + FIntVector(1, 1, 1));
			const float VoxelSize = FMath::Max(VoxelWorld->VoxelSize, 1.0f);
			const float OpenDensity = FMath::Clamp(
				AstrosolItems::MineEditRadiusCm / VoxelSize / 2.0f,
				KINDA_SMALL_NUMBER,
				1.0f);
			{
				FVoxelWriteScopeLock Lock(Data, AimedBounds, TEXT("AstrosolMining aimed voxel"));
				Data.SetValue(AimedVoxel, FVoxelValue(OpenDensity));
			}
			AstrosolMining::MergeMineEditedBounds(EditedBounds, AimedBounds);
		}
		if (!AimedVoxelIsOpen(AimedVoxel, Density))
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining break"),
				TEXT("UAstrosolMiningComponent::CompleteMineBreak"),
				FString::Printf(
					TEXT("Aimed voxel (%d, %d, %d) stayed closed at density %.3f after the 80 cm sphere, so inventory and energy stayed"),
					AimedVoxel.X,
					AimedVoxel.Y,
					AimedVoxel.Z,
					Density));
			return;
		}
		AstrosolLogFailure(
			TEXT("AstrosolMining break"),
			TEXT("UAstrosolMiningComponent::CompleteMineBreak"),
			FString::Printf(
				TEXT("The 80 cm sphere left aimed voxel (%d, %d, %d) closed, so that voxel was opened and the edited chunks were asked to remesh"),
				AimedVoxel.X,
				AimedVoxel.Y,
				AimedVoxel.Z));
	}

	TrimSurroundedMineSpikes(EditedBounds, AimedVoxel);
	RequestMineRemesh(EditedBounds, AimedVoxel);

	const bool bYields = YieldId != EAstrosolItemId::None;
	if ((bYields && !Inventory->CanAddItem(YieldId, 1)) || Survival->GetSuitEnergy() < Cost)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining deposit"),
			TEXT("UAstrosolMiningComponent::CompleteMineBreak"),
			TEXT("Backpack room or suit energy changed while the sphere edit ran, so the opened voxel was kept and no item was granted"));
		return;
	}

	if (!Survival->ConsumeSuitEnergy(Cost) || (bYields && !Inventory->AddItem(YieldId, 1)))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining deposit"),
			TEXT("UAstrosolMiningComponent::CompleteMineBreak"),
			TEXT("Break spent or deposit failed after the aimed voxel opened"));
		return;
	}
	if (YieldId == AstrosolItems::ItemIdFromKey(FName(TEXT("diamond"))))
	{
		const EAstrosolItemId Gem = AstrosolItems::ItemIdFromKey(FName(TEXT("diamond_gemstone")));
		if (Gem != EAstrosolItemId::None && FMath::FRand() < 0.05f)
		{
			if (Inventory->CanAddItem(Gem, 1))
			{
				Inventory->AddItem(Gem, 1);
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolMining diamond gemstone"),
					TEXT("UAstrosolMiningComponent::CompleteMineBreak"),
					TEXT("Diamond break rolled a gemstone, but the backpack had no room"));
			}
		}
	}
	UAstrosolSoundBoard::PlayMine(this);
}

void UAstrosolMiningComponent::TryPlace()
{
	if (PlaceWait > 0.0f || !bHasAim || bAimingRock || !ConverterCanEdit())
	{
		return;
	}
	const FVector EditedAt = AimPoint + AimNormal * (AstrosolItems::MineEditRadiusCm * 0.55f);
	if (FinishPlace())
	{
		PlaceWait = AstrosolItems::PlaceCooldownFromConfig();
		if (UWorld* World = GetWorld())
		{
			PlaceBeamUntil = World->GetTimeSeconds() + AstrosolItems::PlaceBeamSeconds;
		}
		NotifyTerrainEditedAt(EditedAt);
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
	const FName SelectedKey = AstrosolItems::PieceKey(Selected);
	const UAstrosolContentRegistry* PlaceContent = UAstrosolContentRegistry::Get();
	const UAstrosolItemDefinition* SelectedItem = PlaceContent ? PlaceContent->FindItem(SelectedKey) : nullptr;
	if (bCablePending && (!SelectedItem || SelectedItem->MachineKind != FName(TEXT("cable"))))
	{
		ClearCablePending();
	}
	if (AstrosolMining::KeyIsBedrock(SelectedKey))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining bedrock"),
			TEXT("UAstrosolMiningComponent::FinishPlace"),
			TEXT("Bedrock cannot be placed, so the place was refused"));
		return false;
	}
	if (!AstrosolItems::IsPlaceable(Selected) || Inventory->CountItem(Selected) <= 0)
	{
		return false;
	}

	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	const UAstrosolItemDefinition* PlaceItem = Content ? Content->FindItem(SelectedKey) : nullptr;
	if (PlaceItem && PlaceItem->IsBuild())
	{
		UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this);
		const FVector PlaceAt = AimPoint + AimNormal * 50.0f;
		const FIntVector Cell = AAstrosolBuildCube::CellFromWorld(PlaceAt);
		if (!Rooms || Rooms->CellTaken(Cell))
		{
			return false;
		}
		if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
		{
			const FVector Center = AAstrosolBuildCube::WorldFromCell(Cell);
			if (FVector::Dist(Center, Capsule->GetComponentLocation()) < Capsule->GetScaledCapsuleRadius() + 70.0f)
			{
				return false;
			}
		}
		const float Cost = AstrosolGameConfig::GetFloat(TEXT("machine_place_energy"), 0.2f);
		if (Survival->GetSuitEnergy() < Cost)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining place energy"),
				TEXT("UAstrosolMiningComponent::FinishPlace"),
				TEXT("Suit energy is too low to place a building cube"));
			return false;
		}
		if (!Inventory->RemoveItem(Selected, 1))
		{
			return false;
		}
		UWorld* World = GetWorld();
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const bool bFloorOrigin = PlaceItem->BuildKind == FName(TEXT("door"))
			|| PlaceItem->BuildKind == FName(TEXT("ladder"));
		const FVector SpawnAt = bFloorOrigin
			? AAstrosolBuildCube::FloorFromCell(Cell)
			: AAstrosolBuildCube::WorldFromCell(Cell);
		FRotator SpawnRot = FRotator::ZeroRotator;
		if (PlaceItem->BuildKind == FName(TEXT("ladder")))
		{
			const FVector Wall = (-AimNormal).GetSafeNormal2D();
			if (!Wall.IsNearlyZero())
			{
				SpawnRot = FRotationMatrix::MakeFromYZ(Wall, FVector::UpVector).Rotator();
			}
		}
		else if (PlaceItem->BuildKind == FName(TEXT("door")))
		{
			const FVector Face = AimNormal.GetSafeNormal2D();
			if (!Face.IsNearlyZero())
			{
				SpawnRot = FRotationMatrix::MakeFromY(Face).Rotator();
			}
		}
		AAstrosolBuildCube* Cube = World
			? World->SpawnActor<AAstrosolBuildCube>(SpawnAt, SpawnRot, Spawn)
			: nullptr;
		if (!Cube)
		{
			Inventory->AddItem(Selected, 1);
			AstrosolLogFailure(
				TEXT("AstrosolMining place cube"),
				TEXT("UAstrosolMiningComponent::FinishPlace"),
				TEXT("The building cube could not be spawned"));
			return false;
		}
		Cube->SetCell(Cell);
		Cube->Setup(Selected);
		if (Cube->IsPipe())
		{
			Cube->RefreshPipeMesh();
			if (Rooms)
			{
				static const FIntVector Offsets[6] = {
					FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
					FIntVector(0, 1, 0), FIntVector(0, -1, 0),
					FIntVector(0, 0, 1), FIntVector(0, 0, -1)
				};
				for (const FIntVector& Offset : Offsets)
				{
					if (AAstrosolBuildCube* Neighbor = Rooms->FindCube(Cell + Offset))
					{
						if (Neighbor->IsPipe())
						{
							Neighbor->RefreshPipeMesh();
						}
					}
				}
			}
		}
		if (!Survival->ConsumeSuitEnergy(Cost))
		{
			Cube->Destroy();
			Inventory->AddItem(Selected, 1);
			return false;
		}
		UAstrosolSoundBoard::PlayPlace(this);
		return true;
	}

	if (PlaceItem && PlaceItem->MachineKind == FName(TEXT("cable")))
	{
		if (!bCablePending)
		{
			ShowCableTack(AimPoint);
			if (!bCablePending)
			{
				return false;
			}
			UAstrosolSoundBoard::PlayPlace(this);
			return true;
		}
		const float LengthCm = FVector::Dist(PendingCablePoint, AimPoint);
		const int32 Units = AAstrosolCableRun::UnitsForLengthCm(LengthCm);
		if (Inventory->CountItem(Selected) < Units)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining cable units"),
				TEXT("UAstrosolMiningComponent::FinishPlace"),
				TEXT("Not enough cable for that span"));
			return false;
		}
		const float Cost = AstrosolGameConfig::GetFloat(TEXT("machine_place_energy"), 0.2f);
		if (Survival->GetSuitEnergy() < Cost)
		{
			return false;
		}
		if (!Inventory->RemoveItem(Selected, Units))
		{
			return false;
		}
		UWorld* World = GetWorld();
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AAstrosolCableRun* Run = World ? World->SpawnActor<AAstrosolCableRun>(PendingCablePoint, FRotator::ZeroRotator, Spawn) : nullptr;
		if (!Run)
		{
			Inventory->AddItem(Selected, Units);
			AstrosolLogFailure(
				TEXT("AstrosolMining cable spawn"),
				TEXT("UAstrosolMiningComponent::FinishPlace"),
				TEXT("The cable run could not be spawned"));
			return false;
		}
		Run->Setup(PendingCablePoint, AimPoint);
		ClearCablePending();
		if (!Survival->ConsumeSuitEnergy(Cost))
		{
			Run->Destroy();
			Inventory->AddItem(Selected, Units);
			return false;
		}
		UAstrosolSoundBoard::PlayPlace(this);
		return true;
	}

	if (PlaceItem && PlaceItem->IsMachine())
	{
		const bool bFloorOrigin = PlaceItem->MachineKind == FName(TEXT("tank"))
			|| PlaceItem->MachineKind == FName(TEXT("oxygenator"))
			|| PlaceItem->MachineKind == FName(TEXT("thermal"))
			|| PlaceItem->MachineKind == FName(TEXT("storage"));
		FVector PlaceAt = AimPoint + AimNormal * (PlaceItem->MachineSizeCm.Z * 0.5f);
		FRotator PlaceRot = FRotator::ZeroRotator;
		FIntVector PlaceCell = FIntVector::ZeroValue;
		if (bFloorOrigin)
		{
			const FVector CellHint = AimPoint + AimNormal * 50.0f;
			PlaceCell = AAstrosolBuildCube::CellFromWorld(CellHint);
			if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
			{
				if (Rooms->CellTaken(PlaceCell))
				{
					return false;
				}
			}
			PlaceAt = AAstrosolBuildCube::FloorFromCell(PlaceCell);
			FVector Face = (OwnerCharacter->GetActorLocation() - PlaceAt).GetSafeNormal2D();
			if (Face.IsNearlyZero())
			{
				Face = AimNormal.GetSafeNormal2D();
			}
			if (!Face.IsNearlyZero())
			{
				PlaceRot = FRotationMatrix::MakeFromY(-Face).Rotator();
			}
		}
		if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
		{
			const FVector CapsuleCenter = Capsule->GetComponentLocation();
			if (FVector::Dist(PlaceAt, CapsuleCenter) < Capsule->GetScaledCapsuleRadius() + 80.0f)
			{
				return false;
			}
		}
		const float Cost = AstrosolGameConfig::GetFloat(TEXT("machine_place_energy"), 0.2f);
		if (Survival->GetSuitEnergy() < Cost)
		{
			AstrosolLogFailure(
				TEXT("AstrosolMining place energy"),
				TEXT("UAstrosolMiningComponent::FinishPlace"),
				TEXT("Suit energy is too low to place a machine"));
			return false;
		}
		if (!Inventory->RemoveItem(Selected, 1))
		{
			return false;
		}
		UWorld* World = GetWorld();
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		AAstrosolMachine* Machine = World ? World->SpawnActor<AAstrosolMachine>(PlaceAt, PlaceRot, Spawn) : nullptr;
		if (!Machine)
		{
			Inventory->AddItem(Selected, 1);
			AstrosolLogFailure(
				TEXT("AstrosolMining place machine"),
				TEXT("UAstrosolMiningComponent::FinishPlace"),
				TEXT("The machine actor could not be spawned"));
			return false;
		}
		Machine->Setup(Selected);
		if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
		{
			Rooms->NotifyMachine(Machine);
		}
		if (Machine->IsTank() || Machine->IsOxygenator())
		{
			AAstrosolBuildCube::RefreshPipesAround(World, AAstrosolBuildCube::CellFromWorld(Machine->GetActorLocation()));
		}
		if (!Survival->ConsumeSuitEnergy(Cost))
		{
			Machine->Destroy();
			Inventory->AddItem(Selected, 1);
			return false;
		}
		UAstrosolSoundBoard::PlayPlace(this);
		return true;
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

	const int32 PlaceIndex = AstrosolMining::MaterialIndexForKey(SelectedKey);
	if (PlaceIndex != INDEX_NONE
		&& (VoxelWorld->MaterialConfig == EVoxelMaterialConfig::MultiIndex
			|| VoxelWorld->MaterialConfig == EVoxelMaterialConfig::SingleIndex))
	{
		FVoxelPaintMaterial PaintMaterial;
		if (VoxelWorld->MaterialConfig == EVoxelMaterialConfig::SingleIndex)
		{
			PaintMaterial.Type = EVoxelPaintMaterialType::SingleIndex;
			PaintMaterial.SingleIndex.Channel.Channel = static_cast<uint8>(PlaceIndex);
		}
		else
		{
			PaintMaterial.Type = EVoxelPaintMaterialType::MultiIndex;
			PaintMaterial.MultiIndex.Channel.Channel = static_cast<uint8>(PlaceIndex);
			PaintMaterial.MultiIndex.TargetValue = 1.0f;
		}
		UVoxelSphereTools::SetMaterialSphereAsync(
			VoxelWorld,
			PlaceAt,
			AstrosolItems::MineEditRadiusCm,
			PaintMaterial,
			1.0f,
			EVoxelFalloff::Linear,
			0.0f,
			FOnVoxelToolComplete_WithModifiedMaterials(),
			nullptr,
			false,
			false,
			true,
			true);
	}
	else if (PlaceIndex == INDEX_NONE)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMining place material"),
			TEXT("UAstrosolMiningComponent::FinishPlace"),
			FString::Printf(TEXT("Placed %s has no terrain material index, so the added voxels kept the default material"), *SelectedKey.ToString()));
	}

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
	UCameraComponent* Camera = OwnerCharacter ? OwnerCharacter->GetFirstPersonCamera() : nullptr;
	UWorld* World = GetWorld();
	if (!Camera || !World || !Muzzle || !Beam)
	{
		HideBeam();
		return;
	}

	UAstrosolConverterBeam::FShot Shot;
	Shot.From = Muzzle->GetComponentLocation();
	Shot.To = CrosshairPoint();
	if (FVector::Dist(Shot.From, Shot.To) < 8.0f)
	{
		HideBeam();
		return;
	}
	Shot.Eye = Camera->GetComponentLocation();
	Shot.Normal = AimNormal;
	Shot.bTake = bTake;
	Shot.bHit = bHasAim;
	Shot.Heat = bTake ? MineProgress01() : 0.0f;
	Beam->Show(Shot, World->GetDeltaSeconds());
}

void UAstrosolMiningComponent::HideBeam()
{
	if (Beam && GetWorld())
	{
		Beam->Release(GetWorld()->GetDeltaSeconds());
	}
}

void UAstrosolMiningComponent::DrawFaceOutline()
{
	if (!FaceMesh || !bHasAim || bAimingRock)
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
		ClearMineHud();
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
	if (bCablePending)
	{
		const UAstrosolInventoryComponent* Inventory = OwnerCharacter->GetInventory();
		const EAstrosolItemId Selected = Inventory ? Inventory->GetSelectedHotbarItem() : EAstrosolItemId::None;
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		const UAstrosolItemDefinition* Item = Content ? Content->FindItem(AstrosolItems::PieceKey(Selected)) : nullptr;
		if (!Item || Item->MachineKind != FName(TEXT("cable")))
		{
			ClearCablePending();
		}
	}

	const UAstrosolSuitComponent* Suit = OwnerCharacter->GetSuit();
	const bool bHandsBusy = Suit && !Suit->CanHoldConverter();
	if (OwnerCharacter->IsInventoryOpen() || OwnerCharacter->IsCheatMenuOpen() || bHandsBusy || OwnerCharacter->IsInDropPod())
	{
		bHasAim = false;
		bAimingRock = false;
		bAimingCube = false;
		bAimingMeteor = false;
		AimedRock = FAstrosolRockInfo();
		AimedCube.Reset();
		AimedMeteor = FAstrosolMeteorTarget();
		ClearCablePending();
		AimHeldArmAtCrosshair(DeltaTime);
		StopMiningInput();
		HideBeam();
		HideFaceOutline();
		ClearMineHud();
		return;
	}

	UpdateAim();
	AimHeldArmAtCrosshair(DeltaTime);
	if (bHasAim && ConverterCanEdit() && !bAimingRock && !bAimingMeteor)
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
		ClearMineHud();
		return;
	}

	if (bMineHeld && ConverterCanEdit())
	{
		AdvanceMine(DeltaTime);
		DrawBeam(true);
		PushMineHud();
		return;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (bPlaceHeld && ConverterCanEdit())
	{
		TryPlace();
		DrawBeam(false);
		PushMineHud();
		return;
	}

	if (Now < PlaceBeamUntil && ConverterCanEdit())
	{
		DrawBeam(false);
		PushMineHud();
		return;
	}

	HideBeam();
	PushMineHud();
}

UAstrosolHudWidget* UAstrosolMiningComponent::HudWidget() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	return OwnerCharacter ? OwnerCharacter->GetHudWidget() : nullptr;
}

void UAstrosolMiningComponent::NotifyTerrainEditedAt(const FVector& WorldPoint)
{
	if (UAstrosolMinimapSubsystem* Map = UAstrosolMinimapSubsystem::Get(this))
	{
		Map->NotifyTerrainEdited(WorldPoint);
	}
	if (UAstrosolRockField* RockField = UAstrosolRockField::Get(this))
	{
		RockField->NotifyTerrainEdited(WorldPoint);
	}
	if (UAstrosolMeteorField* Meteors = UAstrosolMeteorField::Get(this))
	{
		Meteors->WakeNear(WorldPoint, 400.0f);
	}
	if (UAstrosolDustComponent* Dust = UAstrosolDustComponent::Get(this))
	{
		Dust->NotifyTerrainEdited(WorldPoint);
	}
	if (UAstrosolFootprintSubsystem* Prints = UAstrosolFootprintSubsystem::Get(this))
	{
		Prints->NotifyTerrainEdited(WorldPoint);
	}
	if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
	{
		Rooms->NotifyChanged();
	}
}

void UAstrosolMiningComponent::ClearMineHud()
{
	if (!bLastHudBuriedHint
		&& LastHudBuriedUncoveredPct < 0
		&& LastHudBuriedNeededPct < 0)
	{
		return;
	}

	UAstrosolHudWidget* Hud = HudWidget();
	if (!Hud)
	{
		bLastHudBuriedHint = false;
		LastHudBuriedUncoveredPct = -1;
		LastHudBuriedNeededPct = -1;
		return;
	}

	Hud->SetBuriedBoulderHint(false, 0.0f, 0.0f);
	Hud->SetGroxNotice(FString());
	bLastHudBuriedHint = false;
	LastHudBuriedUncoveredPct = -1;
	LastHudBuriedNeededPct = -1;
}

float UAstrosolMiningComponent::MineProgress01() const
{
	float Need = 0.0f;
	if (bAimingRock)
	{
		Need = AimedRock.MineSeconds * ConverterScale();
	}
	else if (bAimingMeteor)
	{
		const UAstrosolMeteorField* Meteors = UAstrosolMeteorField::Get(this);
		Need = Meteors ? Meteors->MineSeconds(AimedMeteor) * ConverterScale() : 0.0f;
	}
	else if (bAimingCube)
	{
		Need = AstrosolGameConfig::GetFloat(TEXT("cube_mine_seconds"), 2.0f) * ConverterScale();
	}
	else if (bHasAim)
	{
		Need = AstrosolItems::MineSeconds(AimMaterial) * ConverterScale();
	}

	return (Need > 0.0f && MineProgress > 0.0f)
		? FMath::Clamp(MineProgress / Need, 0.0f, 1.0f)
		: 0.0f;
}

void UAstrosolMiningComponent::PushMineHud()
{
	if (!bLastHudBuriedHint
		&& LastHudBuriedUncoveredPct < 0
		&& LastHudBuriedNeededPct < 0)
	{
		return;
	}

	UAstrosolHudWidget* Hud = HudWidget();
	if (!Hud)
	{
		bLastHudBuriedHint = false;
		LastHudBuriedUncoveredPct = -1;
		LastHudBuriedNeededPct = -1;
		return;
	}

	Hud->SetBuriedBoulderHint(false, 0.0f, 0.0f);
	bLastHudBuriedHint = false;
	LastHudBuriedUncoveredPct = -1;
	LastHudBuriedNeededPct = -1;
}
