#include "AstrosolPickup.h"

#include "Astrosol.h"
#include "AstrosolItemTypes.h"
#include "AstrosolRockShapes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConvexElem.h"
#include "StaticMeshResources.h"

AAstrosolPickup::AAstrosolPickup()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Mesh->SetSimulatePhysics(false);
}

void AAstrosolPickup::Setup(EAstrosolItemId InItemId, const FString& MeshPath)
{
	ItemId = InItemId;
	if (MeshPath.IsEmpty())
	{
		AstrosolLogFailure(
			TEXT("AstrosolPickup mesh"),
			TEXT("AAstrosolPickup::Setup"),
			TEXT("Pickup mesh path is empty"));
		return;
	}
	FString Path = MeshPath;
	if (!Path.Contains(TEXT(".")))
	{
		Path += TEXT(".") + FPaths::GetBaseFilename(Path);
	}
	if (UStaticMesh* Art = LoadObject<UStaticMesh>(nullptr, *Path))
	{
		Mesh->SetStaticMesh(Art);
		Mesh->SetWorldScale3D(FVector::OneVector);
		Mesh->EmptyOverrideMaterials();
		if (UBodySetup* Body = Art->GetBodySetup())
		{
			if (Body->AggGeom.ConvexElems.Num() == 0 && Art->GetRenderData() && Art->GetRenderData()->LODResources.Num() > 0)
			{
				const FPositionVertexBuffer& Positions = Art->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
				const int32 VertCount = static_cast<int32>(Positions.GetNumVertices());
				const int32 Step = FMath::Max(1, VertCount / 48);
				FKConvexElem Hull;
				for (int32 Index = 0; Index < VertCount; Index += Step)
				{
					Hull.VertexData.Add(FVector(Positions.VertexPosition(Index)));
				}
				if (Hull.VertexData.Num() >= 4)
				{
					Hull.UpdateElemBox();
					Body->AggGeom.ConvexElems.Add(Hull);
				}
			}
			if (Body->CollisionTraceFlag == CTF_UseComplexAsSimple || Body->AggGeom.ConvexElems.Num() > 0)
			{
				Body->CollisionTraceFlag = CTF_UseSimpleAndComplex;
				Body->InvalidatePhysicsData();
				Body->CreatePhysicsMeshes();
			}
		}
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetEnableGravity(true);
		Mesh->SetSimulatePhysics(true);
		if (!Mesh->IsSimulatingPhysics())
		{
			AstrosolLogFailure(
				TEXT("AstrosolPickup physics"),
				TEXT("AAstrosolPickup::Setup"),
				FString::Printf(TEXT("Pickup mesh %s could not simulate physics, so it stays where it spawned"), *MeshPath));
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolPickup mesh"),
			TEXT("AAstrosolPickup::Setup"),
			FString::Printf(TEXT("Could not load pickup mesh %s"), *MeshPath));
	}
}

AAstrosolPickup* AAstrosolPickup::SpawnAt(
	UWorld* World,
	const FVector& WorldCm,
	EAstrosolItemId ItemId,
	const FString& MeshFolder,
	int32 Variant)
{
	if (!World || ItemId == EAstrosolItemId::None || MeshFolder.IsEmpty())
	{
		AstrosolLogFailure(
			TEXT("AstrosolPickup spawn"),
			TEXT("AAstrosolPickup::SpawnAt"),
			TEXT("World, item, or mesh folder is missing"));
		return nullptr;
	}

	FString MeshPath;
	const FName Key = AstrosolItems::PieceKey(ItemId);
	if (Key == FName(TEXT("basalt_rock")) || Key == FName(TEXT("breccia_rock")))
	{
		// Basalt and breccia pickups use the same small landscape rocks as the surface.
		TArray<int32, TInlineAllocator<8>> Choices;
		const bool bBreccia = Key == FName(TEXT("breccia_rock"));
		for (int32 Shape = 0; Shape < AstrosolRockShapes::NumShapes; ++Shape)
		{
			if (AstrosolRockShapes::Shapes[Shape].Group == AstrosolRockShapes::EGroup::Small
				&& AstrosolRockShapes::Shapes[Shape].bBreccia == bBreccia)
			{
				Choices.Add(Shape);
			}
		}
		if (Choices.Num() == 0)
		{
			AstrosolLogFailure(
				TEXT("AstrosolPickup spawn"),
				TEXT("AAstrosolPickup::SpawnAt"),
				TEXT("No small landscape rock mesh was listed for this pickup"));
			return nullptr;
		}
		const TCHAR* Name = AstrosolRockShapes::Shapes[Choices[FMath::Abs(Variant) % Choices.Num()]].MeshName;
		MeshPath = FString::Printf(TEXT("/Game/Astrosol/Terrain/SurfaceRocks/Meshes/%s.%s"), Name, Name);
	}
	else
	{
		const TCHAR* Suffix = (Variant & 1) ? TEXT("B") : TEXT("A");
		const FString FolderName = FPaths::GetCleanFilename(FPaths::GetPath(MeshFolder));
		if (FolderName.IsEmpty())
		{
			AstrosolLogFailure(
				TEXT("AstrosolPickup spawn"),
				TEXT("AAstrosolPickup::SpawnAt"),
				FString::Printf(TEXT("Pickup mesh folder %s has no drop name"), *MeshFolder));
			return nullptr;
		}
		MeshPath = FString::Printf(TEXT("%s/SM_Drop%s%s"), *MeshFolder, *FolderName, Suffix);
	}

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAstrosolPickup* Pickup = World->SpawnActor<AAstrosolPickup>(WorldCm, FRotator(0.0f, static_cast<float>(Variant * 47), 0.0f), Spawn);
	if (!Pickup)
	{
		AstrosolLogFailure(
			TEXT("AstrosolPickup spawn"),
			TEXT("AAstrosolPickup::SpawnAt"),
			TEXT("The pickup actor could not be spawned"));
		return nullptr;
	}
	Pickup->Setup(ItemId, MeshPath);
	return Pickup;
}
