#include "AstrosolMeteorChunk.h"

#include "Astrosol.h"
#include "AstrosolMeteor.h"
#include "AstrosolMeteorShape.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"

namespace AstrosolMeteorChunkPrivate
{
	// Ground collision only exists close to the player, so a far chunk must not keep falling.
	constexpr double FreezeCm = 3000.0;
	constexpr float SlideSeconds = 0.55f;

	UPhysicalMaterial* Slick()
	{
		static TWeakObjectPtr<UPhysicalMaterial> Cached;
		if (!Cached.IsValid())
		{
			UPhysicalMaterial* Made = NewObject<UPhysicalMaterial>(GetTransientPackage(), TEXT("AstrosolMeteorChunkRock"));
			Made->Friction = 0.35f;
			Made->StaticFriction = 0.35f;
			Made->Restitution = 0.05f;
			Made->AddToRoot();
			Cached = Made;
		}
		return Cached.Get();
	}
}

AAstrosolMeteorChunk::AAstrosolMeteorChunk()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	// Physics needs a simple hull. Mining traces still use the exact triangles.
	Mesh->bUseComplexAsSimpleCollision = false;
	Mesh->bUseAsyncCooking = false;
}

void AAstrosolMeteorChunk::Setup(
	const FAstrosolMeteorChunkRecord& InRecord,
	const TSharedPtr<const FAstrosolMeteorShape, ESPMode::ThreadSafe>& InShape,
	UMaterialInterface* Material)
{
	Record = InRecord;
	Shape = InShape;
	SetActorTransform(Record.Transform);
	Mesh->SetMaterial(0, Material);
	BuildBody();
	SafeLocation = GetActorLocation();
}

void AAstrosolMeteorChunk::BuildBody()
{
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<int32> Indices;
	Shape->PieceMesh(Record.Piece, Record.Half, Positions, Normals, Indices);
	TArray<FVector> Hull;
	FAstrosolMeteorShape::Hull(Positions, 0.95, Hull);
	LocalCenter = FVector::ZeroVector;
	for (const FVector& Point : Hull)
	{
		LocalCenter += Point / Hull.Num();
	}
	Mesh->SetSimulatePhysics(false);
	Mesh->ClearAllMeshSections();
	Mesh->SetCollisionConvexMeshes({ Hull });
	Mesh->CreateMeshSection_LinearColor(
		0, Positions, Indices, Normals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), true);
	Mesh->SetPhysMaterialOverride(AstrosolMeteorChunkPrivate::Slick());
}

void AAstrosolMeteorChunk::Release(const FVector& Out, const FVector& Aside)
{
	// The chunk may pass through the player while it comes loose, so it never traps or throws them.
	bPassesPlayer = true;
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	if (Out.IsNearlyZero())
	{
		StartFalling(FVector::ZeroVector);
		return;
	}
	SlideStart = GetActorLocation();
	SlideOut = Out;
	SlideAside = Aside;
	SlideTime = 0.0f;
	bSliding = true;
	SetActorTickEnabled(true);
}

void AAstrosolMeteorChunk::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bSliding)
	{
		SetActorTickEnabled(false);
		return;
	}
	// On the frame only while the chunk slides out of its hole, because that motion is visible.
	using AstrosolMeteorChunkPrivate::SlideSeconds;
	SlideTime += DeltaSeconds;
	const float OutDone = FMath::Min(1.0f, SlideTime / SlideSeconds);
	const bool bAside = !SlideAside.IsNearlyZero();
	const float AsideDone = bAside ? FMath::Clamp((SlideTime - SlideSeconds * 0.7f) / SlideSeconds, 0.0f, 1.0f) : 1.0f;
	SetActorLocation(SlideStart + SlideOut * (OutDone * OutDone) + SlideAside * (AsideDone * AsideDone));
	if (OutDone >= 1.0f && AsideDone >= 1.0f)
	{
		bSliding = false;
		SetActorTickEnabled(false);
		StartFalling((bAside ? SlideAside : SlideOut).GetSafeNormal() * 200.0);
	}
}

void AAstrosolMeteorChunk::StartFalling(const FVector& Velocity)
{
	FallStarted = GetWorld()->GetTimeSeconds();
	Mesh->SetSimulatePhysics(true);
	if (!Mesh->IsSimulatingPhysics())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorChunk physics"),
			TEXT("AAstrosolMeteorChunk::StartFalling"),
			TEXT("A meteor chunk could not simulate physics, so it stays where it came loose"));
		return;
	}
	if (FBodyInstance* Body = Mesh->GetBodyInstance())
	{
		// A chunk that touches rock as it lets go eases out instead of shooting off.
		Body->SetMaxDepenetrationVelocity(150.0f);
	}
	Mesh->SetPhysicsLinearVelocity(Velocity);
}

float AAstrosolMeteorChunk::MineSeconds() const
{
	return AstrosolMeteorKind::MineSeconds(Record.Variant) * (Record.Half == 0 ? 2.0f : 1.0f);
}

int32 AAstrosolMeteorChunk::HalfAt(const FVector& WorldPoint) const
{
	if (Record.Half != 0 || !Shape)
	{
		return Record.Half;
	}
	FVector N;
	double D = 0.0;
	Shape->SplitPlane(Record.Piece, N, D);
	return (N | GetActorTransform().InverseTransformPosition(WorldPoint)) <= D ? 1 : 2;
}

void AAstrosolMeteorChunk::Mine(const FVector& WorldPoint)
{
	const int32 Broken = HalfAt(WorldPoint);
	if (Broken == Record.Half)
	{
		const FVector At = GetCenter();
		SetActorEnableCollision(false);
		AstrosolMeteorKind::SpawnRocks(GetWorld(), Record.Variant, At, 28.0f, FVector::ZeroVector);
		Destroy();
		return;
	}
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<int32> Indices;
	Shape->PieceMesh(Record.Piece, Broken, Positions, Normals, Indices);
	FVector BrokenCenter = FVector::ZeroVector;
	for (const FVector& Point : Positions)
	{
		BrokenCenter += Point / Positions.Num();
	}
	const FVector At = GetActorTransform().TransformPosition(BrokenCenter);
	Record.Half = 3 - Broken;
	BuildBody();
	StartFalling(FVector::ZeroVector);
	AstrosolMeteorKind::SpawnRocks(GetWorld(), Record.Variant, At, 28.0f, FVector::ZeroVector);
}

FAstrosolMeteorChunkRecord AAstrosolMeteorChunk::GetRecord() const
{
	FAstrosolMeteorChunkRecord Out = Record;
	Out.Transform = GetActorTransform();
	return Out;
}

FVector AAstrosolMeteorChunk::GetCenter() const
{
	return GetActorTransform().TransformPosition(LocalCenter);
}

bool AAstrosolMeteorChunk::IsMoving() const
{
	return bSliding || (Mesh->IsSimulatingPhysics() && Mesh->RigidBodyIsAwake() && Mesh->GetPhysicsLinearVelocity().Size() > 25.0);
}

void AAstrosolMeteorChunk::Wake()
{
	if (Mesh->IsSimulatingPhysics())
	{
		Mesh->WakeRigidBody();
	}
}

void AAstrosolMeteorChunk::UpdateNear(const APawn* Pawn)
{
	using namespace AstrosolMeteorChunkPrivate;
	if (bSliding || !Pawn)
	{
		return;
	}
	const FVector Center = GetCenter();
	const bool bFar = FVector::DistSquared(Center, Pawn->GetActorLocation()) > FreezeCm * FreezeCm;
	if (bFar)
	{
		if (Mesh->IsSimulatingPhysics())
		{
			Mesh->SetSimulatePhysics(false);
		}
		return;
	}
	if (!Mesh->IsSimulatingPhysics())
	{
		FHitResult Ground;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolMeteorChunkGround), false, this);
		Params.AddIgnoredActor(Pawn);
		if (GetWorld()->LineTraceSingleByChannel(Ground, Center, Center - FVector(0.0, 0.0, 10000.0), ECC_WorldStatic, Params))
		{
			StartFalling(FVector::ZeroVector);
		}
		return;
	}
	if (GetActorLocation().Z < SafeLocation.Z - 4000.0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorChunk fell"),
			TEXT("AAstrosolMeteorChunk::UpdateNear"),
			TEXT("A meteor chunk dropped far below where it came loose, so it was put back"));
		Mesh->SetSimulatePhysics(false);
		SetActorLocation(SafeLocation + FVector(0.0, 0.0, 100.0), false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	if (bPassesPlayer && !IsMoving() && GetWorld()->GetTimeSeconds() - FallStarted > 0.6f
		&& !Mesh->Bounds.GetBox().Intersect(Pawn->GetComponentsBoundingBox()))
	{
		bPassesPlayer = false;
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	}
}
