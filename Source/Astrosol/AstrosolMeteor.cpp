#include "AstrosolMeteor.h"

#include "Astrosol.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMeteorLayout.h"
#include "AstrosolMeteorShape.h"
#include "AstrosolPickup.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"

UStaticMesh* AstrosolMeteorKind::LoadMesh(int32 Variant)
{
	static const TCHAR* Materials[] = { TEXT("Basalt"), TEXT("Breccia"), TEXT("Graphite") };
	static const TCHAR* Sizes[] = { TEXT("Small"), TEXT("Medium"), TEXT("Large"), TEXT("Xl") };
	const int32 Material = AstrosolMeteorLayout::MaterialOf(Variant);
	if (Material > 2)
	{
		return nullptr;
	}
	const FString Name = FString::Printf(
		TEXT("SM_Meteor%s%s%s"),
		Materials[Material],
		Sizes[AstrosolMeteorLayout::SizeClassOf(Variant)],
		AstrosolMeteorLayout::ShapeBOf(Variant) ? TEXT("B") : TEXT("A"));
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(
		TEXT("/Game/Astrosol/Terrain/Meteors/%s/Meshes/%s.%s"), Materials[Material], *Name, *Name));
}

const TCHAR* AstrosolMeteorKind::DropFolder(EAstrosolItemId ItemId)
{
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	const FName Key = Content ? Content->KeyForItemId(ItemId) : NAME_None;
	if (Key == FName(TEXT("breccia")) || Key == FName(TEXT("breccia_rock")))
	{
		return TEXT("/Game/Astrosol/Items/Drops/Breccia/Meshes");
	}
	if (Key == FName(TEXT("graphite")) || Key == FName(TEXT("graphite_rock")))
	{
		return TEXT("/Game/Astrosol/Items/Drops/Graphite/Meshes");
	}
	if (Key == FName(TEXT("native_gold")) || Key == FName(TEXT("gold_rock")))
	{
		return TEXT("/Game/Astrosol/Items/Drops/Gold/Meshes");
	}
	if (Key == FName(TEXT("diamond_gemstone")) || Key == FName(TEXT("diamond")) || Key == FName(TEXT("diamond_rock")))
	{
		return TEXT("/Game/Astrosol/Items/Drops/Diamond/Meshes");
	}
	if (Key == FName(TEXT("native_iron")) || Key == FName(TEXT("iron")) || Key == FName(TEXT("iron_rock")))
	{
		return TEXT("/Game/Astrosol/Items/Drops/Iron/Meshes");
	}
	if (Key == FName(TEXT("native_copper")) || Key == FName(TEXT("copper")) || Key == FName(TEXT("copper_rock")))
	{
		return TEXT("/Game/Astrosol/Items/Drops/Copper/Meshes");
	}
	if (Key == FName(TEXT("sphalerite")))
	{
		return TEXT("/Game/Astrosol/Items/Drops/Sphalerite/Meshes");
	}
	return TEXT("/Game/Astrosol/Items/Drops/Basalt/Meshes");
}

EAstrosolItemId AstrosolMeteorKind::OwnDropId(int32 Variant)
{
	switch (AstrosolMeteorLayout::MaterialOf(Variant))
	{
	case AstrosolMeteorLayout::MaterialBreccia:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("breccia_rock")));
	case AstrosolMeteorLayout::MaterialGraphite:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("graphite_rock")));
	default:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("basalt_rock")));
	}
}

EAstrosolItemId AstrosolMeteorKind::ExtraDropId(int32 Variant)
{
	switch (AstrosolMeteorLayout::ExtraOf(Variant))
	{
	case AstrosolMeteorLayout::ExtraGraphite:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("graphite_rock")));
	case AstrosolMeteorLayout::ExtraIron:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("iron_rock")));
	case AstrosolMeteorLayout::ExtraCopper:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("copper_rock")));
	case AstrosolMeteorLayout::ExtraGold:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("gold_rock")));
	case AstrosolMeteorLayout::ExtraDiamond:
		return AstrosolItems::ItemIdFromKey(FName(TEXT("diamond_rock")));
	default:
		return EAstrosolItemId::None;
	}
}

float AstrosolMeteorKind::MineSeconds(int32 Variant)
{
	switch (AstrosolMeteorLayout::MaterialOf(Variant))
	{
	case AstrosolMeteorLayout::MaterialBreccia:
		return AstrosolGameConfig::GetFloat(TEXT("meteor_mine_breccia_s"), 4.0f);
	case AstrosolMeteorLayout::MaterialGraphite:
		return AstrosolGameConfig::GetFloat(TEXT("meteor_mine_graphite_s"), 2.0f);
	default:
		return AstrosolGameConfig::GetFloat(TEXT("meteor_mine_basalt_s"), 6.0f);
	}
}

float AstrosolMeteorKind::DiameterM(int32 Variant, float Scale)
{
	constexpr float AuthoredDiameterM[4] = { 3.5f, 6.5f, 11.0f, 18.0f };
	return AuthoredDiameterM[AstrosolMeteorLayout::SizeClassOf(Variant)] * Scale;
}

bool AstrosolMeteorKind::DropsChunks(int32 Variant, float Scale)
{
	return DiameterM(Variant, Scale) > 5.0f;
}

float AstrosolMeteorKind::PieceSizeCm(int32 Variant, float Scale)
{
	return DropsChunks(Variant, Scale) ? 200.0f : 100.0f;
}

void AstrosolMeteorKind::SpawnRocks(UWorld* World, int32 Variant, const FVector& At, float SpreadCm, const FVector& Velocity)
{
	const int32 Count = 2 + FMath::RandHelper(5);
	const EAstrosolItemId Own = OwnDropId(Variant);
	const EAstrosolItemId Extra = ExtraDropId(Variant);
	TArray<AAstrosolPickup*, TInlineAllocator<8>> Rocks;
	TArray<UPrimitiveComponent*, TInlineAllocator<8>> Bodies;
	float MaxRadius = 20.0f;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const EAstrosolItemId Drop = Extra != EAstrosolItemId::None && Index == Count - 1 ? Extra : Own;
		AAstrosolPickup* Pickup = AAstrosolPickup::SpawnAt(World, At, Drop, DropFolder(Drop), Index);
		UPrimitiveComponent* Body = Pickup ? Cast<UPrimitiveComponent>(Pickup->GetRootComponent()) : nullptr;
		if (Body)
		{
			Body->SetSimulatePhysics(false);
			FVector Origin;
			FVector Extent;
			Pickup->GetActorBounds(true, Origin, Extent);
			MaxRadius = FMath::Max(MaxRadius, Extent.GetMax());
		}
		Rocks.Add(Pickup);
		Bodies.Add(Body);
	}

	// Ring around the mined center, wide enough that neighboring rocks do not overlap.
	const float GapCm = 8.0f;
	float RingCm = FMath::Max(SpreadCm, MaxRadius + GapCm);
	if (Count > 1)
	{
		RingCm = FMath::Max(RingCm, (MaxRadius + GapCm) / FMath::Sin(UE_PI / Count));
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		AAstrosolPickup* Pickup = Rocks[Index];
		UPrimitiveComponent* Body = Bodies[Index];
		if (!Pickup)
		{
			continue;
		}
		const float Angle = Index * UE_TWO_PI / Count;
		const FVector Offset(FMath::Cos(Angle) * RingCm, FMath::Sin(Angle) * RingCm, 0.0f);
		Pickup->SetActorLocation(At + Offset);
		if (Body)
		{
			Body->SetSimulatePhysics(true);
			if (Body->IsSimulatingPhysics())
			{
				Body->SetPhysicsLinearVelocity(Velocity * FMath::FRandRange(0.85f, 1.15f) + FMath::VRand() * 25.0f);
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolMeteor spawn"),
					TEXT("AstrosolMeteorKind::SpawnRocks"),
					TEXT("A meteor rock could not start physics after it was spaced around the mined center"));
			}
		}
	}
}

AAstrosolMeteor::AAstrosolMeteor()
{
	PrimaryActorTick.bCanEverTick = false;
	WholeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WholeMesh"));
	SetRootComponent(WholeMesh);
	WholeMesh->SetMobility(EComponentMobility::Movable);
	WholeMesh->SetCollisionResponseToAllChannels(ECR_Block);
	WholeMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
}

void AAstrosolMeteor::Setup(uint64 InKey, float Scale, UStaticMesh* Mesh)
{
	Key = InKey;
	if (UBodySetup* Body = Mesh->GetBodySetup())
	{
		if (Body->CollisionTraceFlag != CTF_UseComplexAsSimple)
		{
			Body->CollisionTraceFlag = CTF_UseComplexAsSimple;
			Body->InvalidatePhysicsData();
			Body->CreatePhysicsMeshes();
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteor collision"),
			TEXT("AAstrosolMeteor::Setup"),
			TEXT("Meteor mesh has no body setup, so mining traces can miss it"));
	}
	WholeMesh->SetStaticMesh(Mesh);
	WholeMesh->SetWorldScale3D(FVector(Scale));
	WholeMesh->RecreatePhysicsState();
}

void AAstrosolMeteor::HideForNow()
{
	WholeMesh->SetVisibility(false);
	WholeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool AAstrosolMeteor::IsPrepared(const FAstrosolMeteorShape& Shape) const
{
	return Blocks.Num() >= Shape.Blocks.Num();
}

void AAstrosolMeteor::PrepareNext(const FAstrosolMeteorShape& Shape, const TSet<int32>& Removed)
{
	const int32 Block = Blocks.Num();
	Blocks.Add(nullptr);
	RedrawBlock(Shape, Removed, Block);
}

void AAstrosolMeteor::ForgetPieces()
{
	for (UProceduralMeshComponent* Block : Blocks)
	{
		if (Block)
		{
			Block->DestroyComponent();
		}
	}
	Blocks.Empty();
}

void AAstrosolMeteor::RedrawBlock(const FAstrosolMeteorShape& Shape, const TSet<int32>& Removed, int32 Block)
{
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<int32> Indices;
	Shape.BlockMesh(Block, Removed, Positions, Normals, Indices);
	UProceduralMeshComponent* Mesh = Blocks[Block];
	if (Indices.Num() == 0)
	{
		// Solid rock with no open side yet, or nothing left.
		if (Mesh)
		{
			Mesh->DestroyComponent();
			Blocks[Block] = nullptr;
		}
		return;
	}
	if (!Mesh)
	{
		Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->SetCollisionResponseToAllChannels(ECR_Block);
		Mesh->SetCollisionEnabled(bShowingPieces ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		Mesh->SetVisibility(bShowingPieces);
		// The mined meteor never moves, so its exact triangles are its collision.
		Mesh->bUseComplexAsSimpleCollision = true;
		Mesh->bUseAsyncCooking = false;
		Mesh->SetMaterial(0, WholeMesh->GetMaterial(0));
		Mesh->SetupAttachment(WholeMesh);
		Mesh->RegisterComponent();
		Blocks[Block] = Mesh;
	}
	Mesh->CreateMeshSection_LinearColor(
		0, Positions, Indices, Normals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), true);
}

void AAstrosolMeteor::ShowPieces()
{
	bShowingPieces = true;
	for (UProceduralMeshComponent* Block : Blocks)
	{
		if (Block)
		{
			Block->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Block->SetVisibility(true);
		}
	}
	// The pieces and their collision are in place, so the old mesh can go in the same frame.
	HideForNow();
}
