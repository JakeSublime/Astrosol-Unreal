#include "AstrosolBuildCube.h"

#include "Astrosol.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolItemDefinition.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMachine.h"
#include "AstrosolRoom.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

namespace AstrosolBuild
{
	UStaticMesh* LoadMesh(const FString& MeshPath)
	{
		if (MeshPath.IsEmpty())
		{
			return nullptr;
		}
		FString Path = MeshPath;
		if (!Path.Contains(TEXT(".")))
		{
			Path += TEXT(".") + FPaths::GetBaseFilename(Path);
		}
		return LoadObject<UStaticMesh>(nullptr, *Path);
	}

	bool NeighborConnects(UWorld* World, FIntVector Cell)
	{
		if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(World))
		{
			if (AAstrosolBuildCube* Cube = Rooms->FindCube(Cell))
			{
				return Cube->IsPipe();
			}
		}
		if (!World)
		{
			return false;
		}
		const FVector Center = AAstrosolBuildCube::WorldFromCell(Cell);
		for (TActorIterator<AAstrosolMachine> It(World); It; ++It)
		{
			if ((It->IsTank() || It->IsOxygenator())
				&& AAstrosolBuildCube::CellFromWorld(It->GetActorLocation()) == Cell)
			{
				return true;
			}
			if ((It->IsTank() || It->IsOxygenator()) && FVector::Dist(It->GetActorLocation(), Center) < 80.0f)
			{
				return true;
			}
		}
		return false;
	}
}

AAstrosolBuildCube::AAstrosolBuildCube()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
	Leaf->SetupAttachment(Mesh);
	Leaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Leaf->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Mesh->SetStaticMesh(Cube.Object);
	}
}

void AAstrosolBuildCube::BeginPlay()
{
	Super::BeginPlay();
	Cell = CellFromWorld(GetActorLocation());
	if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
	{
		Rooms->RegisterCube(this);
	}
	if (bPipe)
	{
		RefreshPipeMesh();
	}
}

void AAstrosolBuildCube::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const FIntVector GoneCell = Cell;
	const bool bWasPipe = bPipe;
	UWorld* World = GetWorld();
	if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
	{
		Rooms->UnregisterCube(this);
	}
	Super::EndPlay(EndPlayReason);
	if (bWasPipe)
	{
		RefreshPipesAround(World, GoneCell);
	}
}

FIntVector AAstrosolBuildCube::CellFromWorld(const FVector& WorldCm)
{
	return FIntVector(
		FMath::FloorToInt(WorldCm.X / 100.0f),
		FMath::FloorToInt(WorldCm.Y / 100.0f),
		FMath::FloorToInt(WorldCm.Z / 100.0f));
}

FVector AAstrosolBuildCube::WorldFromCell(FIntVector Cell)
{
	return FVector(
		(static_cast<float>(Cell.X) + 0.5f) * 100.0f,
		(static_cast<float>(Cell.Y) + 0.5f) * 100.0f,
		(static_cast<float>(Cell.Z) + 0.5f) * 100.0f);
}

FVector AAstrosolBuildCube::FloorFromCell(FIntVector Cell)
{
	return FVector(
		(static_cast<float>(Cell.X) + 0.5f) * 100.0f,
		(static_cast<float>(Cell.Y) + 0.5f) * 100.0f,
		static_cast<float>(Cell.Z) * 100.0f);
}

void AAstrosolBuildCube::RefreshPipesAround(UWorld* World, FIntVector Cell)
{
	UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(World);
	if (!Rooms)
	{
		return;
	}
	static const FIntVector Offsets[7] = {
		FIntVector::ZeroValue,
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};
	for (const FIntVector& Offset : Offsets)
	{
		if (AAstrosolBuildCube* Cube = Rooms->FindCube(Cell + Offset))
		{
			if (Cube->IsPipe())
			{
				Cube->RefreshPipeMesh();
			}
		}
	}
}

void AAstrosolBuildCube::Setup(EAstrosolItemId InItemId)
{
	ItemId = InItemId;
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	const UAstrosolItemDefinition* Item = Content ? Content->FindItem(AstrosolItems::PieceKey(InItemId)) : nullptr;
	if (!Item || !Item->IsBuild())
	{
		AstrosolLogFailure(
			TEXT("AstrosolBuildCube setup"),
			TEXT("AAstrosolBuildCube::Setup"),
			TEXT("Placed item is missing a build block"));
		return;
	}

	bDoor = Item->BuildKind == FName(TEXT("door"));
	bLadder = Item->BuildKind == FName(TEXT("ladder"));
	bPipe = Item->BuildKind == FName(TEXT("pipe"));
	bAirtight = Item->bAirtight;
	HeatLeak = Item->HeatLeak;
	bOpen = false;
	bHingeRight = false;

	if (bLadder)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}

	if (bDoor)
	{
		if (UStaticMesh* Frame = AstrosolBuild::LoadMesh(TEXT("/Game/Astrosol/Items/Building/Door/Meshes/SM_DoorFrame")))
		{
			Mesh->SetStaticMesh(Frame);
			Mesh->SetWorldScale3D(FVector::OneVector);
			Mesh->EmptyOverrideMaterials();
		}
		if (UStaticMesh* LeafMesh = AstrosolBuild::LoadMesh(TEXT("/Game/Astrosol/Items/Building/Door/Meshes/SM_DoorLeaf")))
		{
			Leaf->SetStaticMesh(LeafMesh);
			Leaf->SetVisibility(true);
			Leaf->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Leaf->SetRelativeLocation(FVector(-40.0f, -8.0f, 0.0f));
		}
		ApplyDoorPose();
		return;
	}

	if (bPipe)
	{
		RefreshPipeMesh();
		return;
	}

	bool bUsedArt = false;
	if (!Item->BuildMesh.IsEmpty())
	{
		if (UStaticMesh* Art = AstrosolBuild::LoadMesh(Item->BuildMesh))
		{
			Mesh->SetStaticMesh(Art);
			Mesh->SetWorldScale3D(FVector::OneVector);
			Mesh->EmptyOverrideMaterials();
			bUsedArt = true;
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolBuildCube mesh"),
				TEXT("AAstrosolBuildCube::Setup"),
				FString::Printf(TEXT("Could not load building mesh %s"), *Item->BuildMesh));
		}
	}
	if (!bUsedArt)
	{
		Mesh->SetWorldScale3D(Item->BuildSizeCm / 100.0f);
		if (UMaterialInterface* Base = Mesh->GetMaterial(0))
		{
			if (UMaterialInstanceDynamic* Dyn = Mesh->CreateDynamicMaterialInstance(0, Base))
			{
				Dyn->SetVectorParameterValue(TEXT("Color"), Item->BuildColor);
			}
		}
	}

	ApplyDoorPose();
}

void AAstrosolBuildCube::RefreshPipeMesh()
{
	if (!bPipe)
	{
		return;
	}
	int32 Mask = 0;
	UWorld* World = GetWorld();
	static const FIntVector Offsets[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};
	for (int32 Bit = 0; Bit < 6; ++Bit)
	{
		if (AstrosolBuild::NeighborConnects(World, Cell + Offsets[Bit]))
		{
			Mask |= (1 << Bit);
		}
	}
	const FString Path = FString::Printf(
		TEXT("/Game/Astrosol/Items/Building/GasLine/Meshes/SM_GasLine_%02d.SM_GasLine_%02d"), Mask, Mask);
	if (UStaticMesh* Art = LoadObject<UStaticMesh>(nullptr, *Path))
	{
		Mesh->SetStaticMesh(Art);
		Mesh->SetWorldScale3D(FVector::OneVector);
		Mesh->EmptyOverrideMaterials();
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolBuildCube pipe mesh"),
			TEXT("AAstrosolBuildCube::RefreshPipeMesh"),
			FString::Printf(TEXT("Could not load gas line mesh %s"), *Path));
	}

}

void AAstrosolBuildCube::RestoreOpen(bool bInOpen)
{
	if (!bDoor)
	{
		return;
	}
	bOpen = bInOpen;
	if (bOpen)
	{
		OpenYaw = 90.0f;
	}
	ApplyDoorPose();
}

void AAstrosolBuildCube::ToggleDoor(const FVector& PlayerCm)
{
	if (!bDoor)
	{
		return;
	}
	if (!bOpen)
	{
		const FVector Local = GetActorTransform().InverseTransformPosition(PlayerCm);
		bHingeRight = Local.X > 0.0f;
		OpenYaw = Local.Y >= 0.0f ? -90.0f : 90.0f;
		if (bHingeRight)
		{
			OpenYaw = -OpenYaw;
		}
	}
	bOpen = !bOpen;
	ApplyDoorPose();
	if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
	{
		Rooms->NotifyChanged();
	}
}

void AAstrosolBuildCube::ApplyDoorPose()
{
	if (!Mesh)
	{
		return;
	}
	if (!bDoor)
	{
		return;
	}
	if (Leaf)
	{
		const float Mirror = bHingeRight ? -1.0f : 1.0f;
		Leaf->SetRelativeScale3D(FVector(Mirror, 1.0f, 1.0f));
		Leaf->SetRelativeLocation(FVector(-40.0f * Mirror, -8.0f, 0.0f));
		if (bOpen)
		{
			Leaf->SetRelativeRotation(FRotator(0.0f, OpenYaw, 0.0f));
			Leaf->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		}
		else
		{
			Leaf->SetRelativeRotation(FRotator::ZeroRotator);
			Leaf->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}
}
