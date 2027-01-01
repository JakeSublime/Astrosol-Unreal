#include "AstrosolMeteorField.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMeteor.h"
#include "AstrosolMeteorLayout.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolPickup.h"
#include "AstrosolTerrainCoverage.h"
#include "AstrosolWorldLayout.h"
#include "Async/Async.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"

namespace AstrosolMeteorFieldPrivate
{
	// Cut a meteor before the player can reach it, and forget an untouched one behind them.
	constexpr double CutNearCm = 4000.0;
	constexpr double ForgetCm = 14000.0;
	constexpr double SeamHoldCm = 10.0;
	constexpr float LooseSeconds = 0.1f;
	constexpr float PrepareSeconds = 0.02f;
	constexpr int32 LooseEachTime = 4;

	AVoxelWorld* FindVoxelWorld(UWorld* World)
	{
		if (World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				if (It->IsCreated())
				{
					return *It;
				}
			}
		}
		return nullptr;
	}

	double RadiusCm(const FAstrosolMeteorState& State)
	{
		return AstrosolMeteorKind::DiameterM(State.Variant, State.Scale) * 50.0;
	}

	/** Width of a piece along a world direction. */
	double WidthAlong(const FAstrosolMeteorState& State, int32 Piece, const FVector& Dir)
	{
		double Lo = TNumericLimits<double>::Max();
		double Hi = -TNumericLimits<double>::Max();
		auto Add = [&](const FVector& Local)
		{
			const double Along = Dir | State.ToWorld.TransformPosition(Local);
			Lo = FMath::Min(Lo, Along);
			Hi = FMath::Max(Hi, Along);
		};
		const FAstrosolMeteorPiece& Self = State.Shape->Pieces[Piece];
		for (const FAstrosolMeteorVertex& Vert : Self.Skin)
		{
			Add(Vert.P);
		}
		for (int32 Wall : Self.Walls)
		{
			for (const FVector& Point : State.Shape->Walls[Wall].Tris)
			{
				Add(Point);
			}
		}
		return FMath::Max(0.0, Hi - Lo);
	}
}

bool UAstrosolMeteorField::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UAstrosolMeteorField::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsGameWorld())
	{
		InWorld.GetTimerManager().SetTimer(StreamTimer, this, &UAstrosolMeteorField::OnStreamTimer, 0.25f, true);
	}
}

void UAstrosolMeteorField::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StreamTimer);
		World->GetTimerManager().ClearTimer(LooseTimer);
		World->GetTimerManager().ClearTimer(PrepareTimer);
	}
	States.Empty();
	Chunks.Empty();
	WaitingChunks.Empty();
	Coverage.Reset();
	Super::Deinitialize();
}

UAstrosolMeteorField* UAstrosolMeteorField::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAstrosolMeteorField>() : nullptr;
}

bool UAstrosolMeteorField::IsTarget(const FHitResult& Hit) const
{
	const AActor* Actor = Hit.GetActor();
	return Actor && (Actor->IsA<AAstrosolMeteor>() || Actor->IsA<AAstrosolMeteorChunk>());
}

FAstrosolMeteorTarget UAstrosolMeteorField::FindTarget(const FHitResult& Hit, const FAstrosolMeteorTarget& Previous)
{
	FAstrosolMeteorTarget Target;
	// A step into the rock, so a point on a cut wall belongs to the piece that is still there.
	const FVector Inside = Hit.ImpactPoint - Hit.ImpactNormal.GetSafeNormal();
	if (const AAstrosolMeteorChunk* Chunk = Cast<AAstrosolMeteorChunk>(Hit.GetActor()))
	{
		Target.Actor = Hit.GetActor();
		Target.Key = Chunk->GetRecord().Key;
		// The half is chosen when the mine finishes, so looking across the middle does not restart it.
		Target.Piece = Chunk->GetRecord().Half;
		Target.bChunk = true;
		return Target;
	}
	const AAstrosolMeteor* Meteor = Cast<AAstrosolMeteor>(Hit.GetActor());
	const FAstrosolMeteorState* State = Meteor ? States.Find(Meteor->GetKey()) : nullptr;
	if (!State)
	{
		return Target;
	}
	Target.Actor = Hit.GetActor();
	Target.Key = Meteor->GetKey();
	if (!State->Shape)
	{
		RequestShape(Target.Key, false);
		return Target;
	}

	// The pieces were cut so that each one is exactly the rock nearest its seed.
	const FVector Local = State->ToWorld.InverseTransformPosition(Inside);
	const TArray<FAstrosolMeteorPiece>& Pieces = State->Shape->Pieces;
	double BestSq = TNumericLimits<double>::Max();
	for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
	{
		const double DistSq = FVector::DistSquared(Pieces[Piece].Seed, Local);
		if (DistSq < BestSq && !State->Removed.Contains(Piece))
		{
			BestSq = DistSq;
			Target.Piece = Piece;
		}
	}
	if (Previous.Actor == Target.Actor && Previous.Piece != Target.Piece && Target.Piece != INDEX_NONE
		&& Pieces.IsValidIndex(Previous.Piece) && !State->Removed.Contains(Previous.Piece))
	{
		const FVector Old = Pieces[Previous.Piece].Seed;
		const double PastSeam = (FVector::DistSquared(Old, Local) - BestSq) / (2.0 * FMath::Max(FVector::Dist(Old, Pieces[Target.Piece].Seed), 1.0));
		if (PastSeam * State->Scale < AstrosolMeteorFieldPrivate::SeamHoldCm)
		{
			Target.Piece = Previous.Piece;
		}
	}
	return Target;
}

float UAstrosolMeteorField::MineSeconds(const FAstrosolMeteorTarget& Target) const
{
	if (const AAstrosolMeteorChunk* Chunk = Cast<AAstrosolMeteorChunk>(Target.Actor.Get()))
	{
		return Chunk->MineSeconds();
	}
	const FAstrosolMeteorState* State = States.Find(Target.Key);
	return State ? AstrosolMeteorKind::MineSeconds(State->Variant) : 0.0f;
}

EAstrosolItemId UAstrosolMeteorField::DropId(const FAstrosolMeteorTarget& Target) const
{
	if (const AAstrosolMeteorChunk* Chunk = Cast<AAstrosolMeteorChunk>(Target.Actor.Get()))
	{
		return AstrosolMeteorKind::OwnDropId(Chunk->GetRecord().Variant);
	}
	const FAstrosolMeteorState* State = States.Find(Target.Key);
	return State ? AstrosolMeteorKind::OwnDropId(State->Variant) : EAstrosolItemId::None;
}

bool UAstrosolMeteorField::IsReady(const FAstrosolMeteorTarget& Target) const
{
	if (!Target.IsValid() || Target.bChunk)
	{
		return Target.IsValid();
	}
	const FAstrosolMeteorState* State = States.Find(Target.Key);
	return State && State->Shape && Target.Piece != INDEX_NONE && State->Actor.IsValid() && State->Actor->IsPrepared(*State->Shape);
}

bool UAstrosolMeteorField::Mine(const FAstrosolMeteorTarget& Target, const FVector& HitPoint, const FVector& LookDir)
{
	const double StartTime = FPlatformTime::Seconds();
	if (AAstrosolMeteorChunk* Chunk = Cast<AAstrosolMeteorChunk>(Target.Actor.Get()))
	{
		const FVector At = Chunk->GetCenter();
		Chunk->Mine(HitPoint + LookDir);
		WakeNear(At, 400.0f);
		return true;
	}
	FAstrosolMeteorState* State = States.Find(Target.Key);
	if (!State || !IsReady(Target) || !State->Shape->Pieces.IsValidIndex(Target.Piece) || State->Removed.Contains(Target.Piece))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorField mine"),
			TEXT("UAstrosolMeteorField::Mine"),
			FString::Printf(TEXT("Aimed meteor piece %d is not there to mine"), Target.Piece));
		return false;
	}

	State->Removed.Add(Target.Piece);
	State->Loose.Remove(Target.Piece);
	const FVector At = State->ToWorld.TransformPosition(State->Shape->Pieces[Target.Piece].Centroid);
	// The hole opens first, so what comes out has room.
	Redraw(*State, { Target.Piece });
	ReleasePiece(Target.Key, *State, Target.Piece, true, LookDir);
	QueueLoosePieces(*State);
	if (State->Loose.Num() > 0)
	{
		StartTimer(LooseTimer, &UAstrosolMeteorField::OnLooseTimer, AstrosolMeteorFieldPrivate::LooseSeconds);
	}
	WakeNear(At, 600.0f);
	if (State->Removed.Num() >= State->Shape->Pieces.Num())
	{
		RemoveWholeMeteor(Target.Key);
	}
	LastMineMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;
	if (LastMineMs > 25.0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorField slow mine"),
			TEXT("UAstrosolMeteorField::Mine"),
			FString::Printf(TEXT("Taking out one meteor piece took %.1f ms, which can show as a hitch"), LastMineMs));
	}
	return true;
}

void UAstrosolMeteorField::Redraw(FAstrosolMeteorState& State, const TArray<int32>& Gone)
{
	AAstrosolMeteor* Meteor = State.Actor.Get();
	if (!Meteor)
	{
		return;
	}
	TSet<int32> Changed;
	for (int32 Piece : Gone)
	{
		Changed.Add(State.Shape->Pieces[Piece].Block);
		for (int32 Wall : State.Shape->Pieces[Piece].Walls)
		{
			Changed.Add(State.Shape->Pieces[State.Shape->Walls[Wall].Other(Piece)].Block);
		}
	}
	for (int32 Block : Changed)
	{
		Meteor->RedrawBlock(*State.Shape, State.Removed, Block);
	}
	if (!Meteor->IsShowingPieces())
	{
		Meteor->ShowPieces();
	}
}

void UAstrosolMeteorField::StartTimer(FTimerHandle& Timer, void (UAstrosolMeteorField::*Work)(), float Seconds)
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (!Timers.IsTimerActive(Timer))
	{
		Timers.SetTimer(Timer, this, Work, Seconds, true);
	}
}

void UAstrosolMeteorField::OnPrepareTimer()
{
	for (TPair<uint64, FAstrosolMeteorState>& Pair : States)
	{
		AAstrosolMeteor* Meteor = Pair.Value.Actor.Get();
		if (!Meteor || !Pair.Value.Shape || Meteor->IsPrepared(*Pair.Value.Shape))
		{
			continue;
		}
		const double Start = FPlatformTime::Seconds();
		while (!Meteor->IsPrepared(*Pair.Value.Shape) && FPlatformTime::Seconds() - Start < 0.001)
		{
			Meteor->PrepareNext(*Pair.Value.Shape, Pair.Value.Removed);
		}
		if (Meteor->IsPrepared(*Pair.Value.Shape))
		{
			FinishPrepare(Pair.Key, Pair.Value);
		}
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(PrepareTimer);
}

void UAstrosolMeteorField::FinishPrepare(uint64 Key, FAstrosolMeteorState& State)
{
	if (State.Removed.Num() == 0)
	{
		return;
	}
	// A meteor mined earlier, back in range or just loaded.
	State.Actor->ShowPieces();
	QueueLoosePieces(State);
	if (State.Loose.Num() > 0)
	{
		StartTimer(LooseTimer, &UAstrosolMeteorField::OnLooseTimer, AstrosolMeteorFieldPrivate::LooseSeconds);
	}
}

FVector UAstrosolMeteorField::ExitDirection(const FAstrosolMeteorState& State, int32 Piece, const FVector& LookDir) const
{
	const FAstrosolMeteorPiece& Self = State.Shape->Pieces[Piece];
	FVector Open = FVector::ZeroVector;
	double Area = 0.0;
	for (int32 Index = 0; Index + 2 < Self.Skin.Num(); Index += 3)
	{
		const FVector A = Self.Skin[Index].P;
		const FVector B = Self.Skin[Index + 1].P;
		const FVector C = Self.Skin[Index + 2].P;
		if (State.ToWorld.TransformPosition((A + B + C) / 3.0).Z < State.GroundZ)
		{
			continue;
		}
		const double Size = FVector::CrossProduct(B - A, C - A).Size() * 0.5;
		Open += (Self.Skin[Index].N + Self.Skin[Index + 1].N + Self.Skin[Index + 2].N).GetSafeNormal() * Size;
		Area += Size;
	}
	for (int32 WallIndex : Self.Walls)
	{
		const FAstrosolMeteorWall& Wall = State.Shape->Walls[WallIndex];
		if (State.Removed.Contains(Wall.Other(Piece)))
		{
			Open += (Wall.A == Piece ? Wall.Normal : -Wall.Normal) * Wall.Area;
			Area += Wall.Area;
		}
	}
	FVector Out = Area > 0.0 ? State.ToWorld.TransformVectorNoScale(Open / Area) : FVector::ZeroVector;
	// The side the player mined from is always open.
	Out -= LookDir * 0.5;
	// Near the ground there is no room below.
	const double Height = State.ToWorld.TransformPosition(Self.Centroid).Z - State.GroundZ;
	if (Height < AstrosolMeteorKind::PieceSizeCm(State.Variant, State.Scale) * 1.5)
	{
		Out.Z = FMath::Max(Out.Z, 0.05);
	}
	return Out.GetSafeNormal(UE_SMALL_NUMBER, -LookDir);
}

void UAstrosolMeteorField::ReleasePiece(uint64 Key, FAstrosolMeteorState& State, int32 Piece, bool bMined, const FVector& LookDir)
{
	using namespace AstrosolMeteorFieldPrivate;
	UWorld* World = GetWorld();
	const FVector Center = State.ToWorld.TransformPosition(State.Shape->Pieces[Piece].Centroid);
	const FVector Rock = State.ToWorld.GetLocation();
	const FVector Out = bMined ? ExitDirection(State, Piece, LookDir) : FVector::ZeroVector;
	const double Size = AstrosolMeteorKind::PieceSizeCm(State.Variant, State.Scale);
	// Sideways and downhill, for a piece whose only way out is up.
	FVector Aside = FVector(Center.X - Rock.X, Center.Y - Rock.Y, 0.0);
	Aside = Aside.Size() > Size * 0.25 ? Aside.GetSafeNormal() : FVector(LookDir.X, LookDir.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);

	if (!AstrosolMeteorKind::DropsChunks(State.Variant, State.Scale))
	{
		FVector Velocity = FVector::ZeroVector;
		FVector At = Center;
		if (bMined)
		{
			// Thrown just hard enough to clear the meteor and land on the ground beside it.
			const FVector Flat = FVector(Out.X, Out.Y, 0.0);
			const FVector Side = Flat.Size() > 0.35 ? Flat.GetSafeNormal() : Aside;
			const double Up = Out.Z > 0.5 ? 260.0 : 60.0;
			const double Gravity = FMath::Max(1.0, static_cast<double>(FMath::Abs(World->GetGravityZ())));
			const double Height = FMath::Max(0.0, Center.Z - State.GroundZ);
			const double Air = (Up + FMath::Sqrt(Up * Up + 2.0 * Gravity * Height)) / Gravity;
			const double Distance = FMath::Max(60.0, RadiusCm(State) + 40.0 - ((Center - Rock) | Side));
			Velocity = Side * FMath::Clamp(Distance / FMath::Max(Air, 0.1), 60.0, 450.0) + FVector(0.0, 0.0, Up);
			At += Out * Size * 0.35;
		}
		AstrosolMeteorKind::SpawnRocks(World, State.Variant, At, 22.0f, Velocity);
		return;
	}

	FAstrosolMeteorChunkRecord Record;
	Record.Key = Key;
	Record.Variant = State.Variant;
	Record.Scale = State.Scale;
	Record.Piece = Piece;
	Record.Transform = State.ToWorld;
	AAstrosolMeteorChunk* Chunk = SpawnChunk(Record, State.Shape);
	if (!Chunk)
	{
		return;
	}
	if (!bMined)
	{
		Chunk->Release(FVector::ZeroVector, FVector::ZeroVector);
		return;
	}
	double Distance = WidthAlong(State, Piece, Out) * 1.02;
	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolMeteorChunkPath), false, Chunk);
	Params.AddIgnoredActor(State.Actor.Get());
	Params.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(World, 0));
	if (World->LineTraceSingleByChannel(Wall, Center, Center + Out * (Distance + Size * 0.5), ECC_WorldStatic, Params))
	{
		Distance = FMath::Clamp(Wall.Distance - Size * 0.5, Distance * 0.3, Distance);
	}
	const bool bLift = Out.Z > 0.5;
	Chunk->Release(Out * Distance, bLift ? Aside * (WidthAlong(State, Piece, Aside) * 1.2) : FVector::ZeroVector);
}

void UAstrosolMeteorField::QueueLoosePieces(FAstrosolMeteorState& State) const
{
	const FAstrosolMeteorShape& Shape = *State.Shape;
	const int32 Num = Shape.Pieces.Num();
	TArray<int32> Group;
	Group.Init(INDEX_NONE, Num);
	struct FGroup
	{
		double Volume = 0.0;
		bool bGrounded = false;
	};
	TArray<FGroup> Groups;
	TArray<int32> Open;
	for (int32 Start = 0; Start < Num; ++Start)
	{
		if (Group[Start] != INDEX_NONE || State.Removed.Contains(Start))
		{
			continue;
		}
		const int32 Id = Groups.AddDefaulted();
		Group[Start] = Id;
		Open.Add(Start);
		while (Open.Num() > 0)
		{
			const int32 Piece = Open.Pop();
			Groups[Id].Volume += Shape.Pieces[Piece].Volume;
			Groups[Id].bGrounded |= State.Grounded.Contains(Piece);
			for (int32 WallIndex : Shape.Pieces[Piece].Walls)
			{
				const FAstrosolMeteorWall& Wall = Shape.Walls[WallIndex];
				const int32 Other = Wall.Other(Piece);
				if (Group[Other] == INDEX_NONE && !State.Removed.Contains(Other) && Shape.WallHolds(Wall))
				{
					Group[Other] = Id;
					Open.Add(Other);
				}
			}
		}
	}
	// A rock whose buried part is all mined still rests on something, so its biggest part stays.
	if (Groups.Num() > 0 && !Groups.ContainsByPredicate([](const FGroup& Item) { return Item.bGrounded; }))
	{
		int32 Biggest = 0;
		for (int32 Id = 1; Id < Groups.Num(); ++Id)
		{
			Biggest = Groups[Id].Volume > Groups[Biggest].Volume ? Id : Biggest;
		}
		Groups[Biggest].bGrounded = true;
	}
	State.Loose.Reset();
	for (int32 Piece = 0; Piece < Num; ++Piece)
	{
		if (Group[Piece] != INDEX_NONE && !Groups[Group[Piece]].bGrounded)
		{
			State.Loose.Add(Piece);
		}
	}
	State.Loose.Sort([&](int32 A, int32 B)
	{
		return State.ToWorld.TransformPosition(Shape.Pieces[A].Centroid).Z < State.ToWorld.TransformPosition(Shape.Pieces[B].Centroid).Z;
	});
}

void UAstrosolMeteorField::OnLooseTimer()
{
	bool bMore = false;
	TArray<uint64> Gone;
	for (TPair<uint64, FAstrosolMeteorState>& Pair : States)
	{
		FAstrosolMeteorState& State = Pair.Value;
		if (State.Loose.Num() == 0 || !State.Shape || !State.Actor.IsValid() || !State.Actor->IsPrepared(*State.Shape))
		{
			continue;
		}
		const int32 Count = FMath::Min(AstrosolMeteorFieldPrivate::LooseEachTime, State.Loose.Num());
		TArray<int32> Now(State.Loose.GetData(), Count);
		State.Loose.RemoveAt(0, Count);
		State.Removed.Append(Now);
		Redraw(State, Now);
		for (int32 Piece : Now)
		{
			ReleasePiece(Pair.Key, State, Piece, false, FVector::ForwardVector);
		}
		bMore |= State.Loose.Num() > 0;
		if (State.Removed.Num() >= State.Shape->Pieces.Num())
		{
			Gone.Add(Pair.Key);
		}
	}
	for (uint64 Key : Gone)
	{
		RemoveWholeMeteor(Key);
	}
	if (!bMore)
	{
		GetWorld()->GetTimerManager().ClearTimer(LooseTimer);
	}
}

AAstrosolMeteorChunk* UAstrosolMeteorField::SpawnChunk(const FAstrosolMeteorChunkRecord& Record, const TSharedPtr<const FAstrosolMeteorShape, ESPMode::ThreadSafe>& Shape)
{
	UStaticMesh* Mesh = AstrosolMeteorKind::LoadMesh(Record.Variant);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAstrosolMeteorChunk* Chunk = Mesh && Shape && Shape->Pieces.IsValidIndex(Record.Piece)
		? GetWorld()->SpawnActor<AAstrosolMeteorChunk>(Record.Transform.GetLocation(), Record.Transform.Rotator(), Spawn)
		: nullptr;
	if (!Chunk)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorField chunk"),
			TEXT("UAstrosolMeteorField::SpawnChunk"),
			FString::Printf(TEXT("Meteor piece %d could not become a loose chunk"), Record.Piece));
		return nullptr;
	}
	Chunk->Setup(Record, Shape, Mesh->GetMaterial(0));
	Chunks.Add(Chunk);
	return Chunk;
}

void UAstrosolMeteorField::WakeNear(const FVector& WorldPoint, float RadiusCm)
{
	for (const TWeakObjectPtr<AAstrosolMeteorChunk>& Weak : Chunks)
	{
		AAstrosolMeteorChunk* Chunk = Weak.Get();
		if (Chunk && FVector::DistSquared(Chunk->GetCenter(), WorldPoint) < FMath::Square(RadiusCm))
		{
			Chunk->Wake();
		}
	}
	for (TActorIterator<AAstrosolPickup> It(GetWorld()); It; ++It)
	{
		UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(It->GetRootComponent());
		if (Body && Body->IsSimulatingPhysics() && FVector::DistSquared(It->GetActorLocation(), WorldPoint) < FMath::Square(RadiusCm))
		{
			Body->WakeRigidBody();
		}
	}
}

void UAstrosolMeteorField::RemoveWholeMeteor(uint64 Key)
{
	if (const FAstrosolMeteorState* State = States.Find(Key))
	{
		if (AAstrosolMeteor* Meteor = State->Actor.Get())
		{
			Meteor->Destroy();
		}
		States.Remove(Key);
	}
	AVoxelWorld* VoxelWorld = AstrosolMeteorFieldPrivate::FindVoxelWorld(GetWorld());
	const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = VoxelWorld ? FAstrosolWorldLayout::Find(VoxelWorld) : nullptr;
	const int32 Layer = Layout ? Layout->FindLayer(AstrosolMeteorLayout::LayerName()) : INDEX_NONE;
	if (Layer == INDEX_NONE)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorField remove"),
			TEXT("UAstrosolMeteorField::RemoveWholeMeteor"),
			TEXT("A fully mined meteor could not be recorded, so it can come back"));
		return;
	}
	Layout->MarkRemoved(Layer, Key);
}

void UAstrosolMeteorField::RequestShape(uint64 Key, bool bNow)
{
	FAstrosolMeteorState* State = States.Find(Key);
	if (!State || State->Shape || (State->bCutting && !bNow))
	{
		return;
	}
	TSharedRef<FAstrosolMeteorSource, ESPMode::ThreadSafe> Source = MakeShared<FAstrosolMeteorSource, ESPMode::ThreadSafe>();
	if (!FAstrosolMeteorSource::Read(AstrosolMeteorKind::LoadMesh(State->Variant), *Source))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorField shape"),
			TEXT("UAstrosolMeteorField::RequestShape"),
			FString::Printf(TEXT("Meteor mesh for variant %d could not be read, so it cannot be mined"), State->Variant));
		State->bCutting = true;
		return;
	}
	const double Step = AstrosolMeteorKind::PieceSizeCm(State->Variant, State->Scale) / FMath::Max(State->Scale, 0.01f);
	if (bNow)
	{
		OnShapeReady(Key, FAstrosolMeteorShape::Build(*Source, Key, Step));
		return;
	}
	State->bCutting = true;
	TWeakObjectPtr<UAstrosolMeteorField> Self(this);
	Async(EAsyncExecution::ThreadPool, [Self, Source, Key, Step]()
	{
		TSharedRef<const FAstrosolMeteorShape, ESPMode::ThreadSafe> Shape = FAstrosolMeteorShape::Build(*Source, Key, Step);
		AsyncTask(ENamedThreads::GameThread, [Self, Key, Shape]()
		{
			if (UAstrosolMeteorField* Field = Self.Get())
			{
				Field->OnShapeReady(Key, Shape);
			}
		});
	});
}

void UAstrosolMeteorField::OnShapeReady(uint64 Key, const TSharedRef<const FAstrosolMeteorShape, ESPMode::ThreadSafe>& Shape)
{
	FAstrosolMeteorState* State = States.Find(Key);
	if (!State || State->Shape)
	{
		return;
	}
	State->bCutting = false;
	State->Shape = Shape;
	if (!Shape->Problem.IsEmpty())
	{
		AstrosolLogFailure(TEXT("AstrosolMeteorField pieces"), TEXT("UAstrosolMeteorField::OnShapeReady"), Shape->Problem);
	}
	State->Grounded.Reset();
	for (int32 Piece = 0; Piece < Shape->Pieces.Num(); ++Piece)
	{
		if (Shape->Pieces[Piece].Bounds.TransformBy(State->ToWorld).Min.Z <= State->GroundZ)
		{
			State->Grounded.Add(Piece);
		}
	}
	if (State->Actor.IsValid())
	{
		StartTimer(PrepareTimer, &UAstrosolMeteorField::OnPrepareTimer, AstrosolMeteorFieldPrivate::PrepareSeconds);
	}
}

void UAstrosolMeteorField::UpdateChunks(const APawn* Pawn)
{
	for (int32 Index = WaitingChunks.Num() - 1; Index >= 0; --Index)
	{
		const FAstrosolMeteorChunkRecord Record = WaitingChunks[Index];
		FAstrosolMeteorState& State = States.FindOrAdd(Record.Key);
		State.Variant = Record.Variant;
		State.Scale = Record.Scale;
		if (State.Shape)
		{
			WaitingChunks.RemoveAt(Index);
			SpawnChunk(Record, State.Shape);
		}
		else
		{
			RequestShape(Record.Key, false);
		}
	}
	for (int32 Index = Chunks.Num() - 1; Index >= 0; --Index)
	{
		if (AAstrosolMeteorChunk* Chunk = Chunks[Index].Get())
		{
			Chunk->UpdateNear(Pawn);
		}
		else
		{
			Chunks.RemoveAtSwap(Index);
		}
	}
}

void UAstrosolMeteorField::OnStreamTimer()
{
	using namespace AstrosolMeteorFieldPrivate;
	UWorld* World = GetWorld();
	AVoxelWorld* VoxelWorld = FindVoxelWorld(World);
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = VoxelWorld ? FAstrosolWorldLayout::Find(VoxelWorld) : nullptr;
	if (!Pawn || !Layout)
	{
		return;
	}
	const int32 Layer = Layout->FindLayer(AstrosolMeteorLayout::LayerName());
	if (Layer == INDEX_NONE)
	{
		AstrosolLogFailure(
			TEXT("AstrosolMeteorField layer"),
			TEXT("UAstrosolMeteorField::OnStreamTimer"),
			TEXT("World layout has no meteor layer"));
		return;
	}
	if (!Coverage)
	{
		Coverage = MakeShared<FAstrosolTerrainCoverage>();
	}
	Coverage->Refresh(VoxelWorld);

	const FVector PawnWorld = Pawn->GetActorLocation();
	const FVoxelVector PawnLocal = VoxelWorld->GlobalToLocalFloat(PawnWorld);
	const FVector2D PawnVoxel(static_cast<double>(PawnLocal.X), static_cast<double>(PawnLocal.Y));
	Layout->SetFocus(PawnVoxel);
	const double RangeM = AstrosolGameConfig::GetFloat(TEXT("meteor_range_m"), 750.0f);
	const int32 CellSize = AstrosolMeteorLayout::CellSize;
	const int32 MinCellX = FMath::FloorToInt32((PawnVoxel.X - RangeM) / CellSize);
	const int32 MaxCellX = FMath::FloorToInt32((PawnVoxel.X + RangeM) / CellSize);
	const int32 MinCellY = FMath::FloorToInt32((PawnVoxel.Y - RangeM) / CellSize);
	const int32 MaxCellY = FMath::FloorToInt32((PawnVoxel.Y + RangeM) / CellSize);

	TSet<uint64> Seen;
	for (int32 CellY = MinCellY; CellY <= MaxCellY; ++CellY)
	{
		for (int32 CellX = MinCellX; CellX <= MaxCellX; ++CellX)
		{
			const FAstrosolWorldFeatureCellPtr Found = Layout->FindCell(Layer, FIntPoint(CellX, CellY));
			const FAstrosolWorldFeatureCellRef Cell = Found.IsValid() ? Found.ToSharedRef() : Layout->GetCell(Layer, FIntPoint(CellX, CellY));
			for (const FAstrosolWorldFeature& Feature : Cell->Features)
			{
				if (Layout->IsRemoved(Layer, Feature.Key))
				{
					continue;
				}
				FAstrosolMeteorState* Known = States.Find(Feature.Key);
				const bool bLive = Known && Known->Actor.IsValid();
				const FVector At = VoxelWorld->LocalToGlobalFloat(FVoxelVector(Feature.VoxelLocation));
				const double Gap = FVector::Dist(At, PawnWorld) - AstrosolMeteorKind::DiameterM(Feature.Variant, Feature.Scale) * 50.0;
				const int32 LOD = Coverage->GetLOD(Feature.VoxelLocation.X, Feature.VoxelLocation.Y, Feature.VoxelLocation.Z);
				// A close meteor stays put while the ground under it rebuilds.
				if (Coverage->IsAvailable() && LOD == INDEX_NONE && !(bLive && Gap < ForgetCm))
				{
					continue;
				}
				Seen.Add(Feature.Key);
				if (!bLive)
				{
					UStaticMesh* Mesh = AstrosolMeteorKind::LoadMesh(Feature.Variant);
					FActorSpawnParameters Spawn;
					Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					const FQuat Turn = VoxelWorld->GetActorQuat() * Feature.Rotation;
					AAstrosolMeteor* Meteor = Mesh ? World->SpawnActor<AAstrosolMeteor>(At, Turn.Rotator(), Spawn) : nullptr;
					if (!Meteor)
					{
						AstrosolLogFailure(
							TEXT("AstrosolMeteorField spawn"),
							TEXT("UAstrosolMeteorField::OnStreamTimer"),
							FString::Printf(TEXT("Meteor variant %d could not be spawned"), Feature.Variant));
						continue;
					}
					Meteor->Setup(Feature.Key, Feature.Scale, Mesh);
					FAstrosolMeteorState& State = States.FindOrAdd(Feature.Key);
					State.Variant = Feature.Variant;
					State.Scale = Feature.Scale;
					State.ToWorld = Meteor->GetActorTransform();
					State.GroundZ = VoxelWorld->LocalToGlobalFloat(FVoxelVector(FVector(Feature.VoxelLocation.X, Feature.VoxelLocation.Y, Feature.GroundZ))).Z;
					State.Actor = Meteor;
					if (State.Removed.Num() > 0)
					{
						if (State.Shape)
						{
							// Cut earlier, possibly before this meteor's place in the world was known.
							const TSharedRef<const FAstrosolMeteorShape, ESPMode::ThreadSafe> Shape = State.Shape.ToSharedRef();
							State.Shape.Reset();
							OnShapeReady(Feature.Key, Shape);
						}
						else
						{
							RequestShape(Feature.Key, Gap < CutNearCm);
						}
						Meteor->HideForNow();
						// Right beside the player, a mined meteor has to be solid before they can fall through it.
						while (Gap < CutNearCm && State.Shape && !Meteor->IsPrepared(*State.Shape))
						{
							Meteor->PrepareNext(*State.Shape, State.Removed);
							if (Meteor->IsPrepared(*State.Shape))
							{
								FinishPrepare(Feature.Key, State);
							}
						}
					}
				}
				if (Gap < CutNearCm + AstrosolMeteorKind::DiameterM(Feature.Variant, Feature.Scale) * 100.0)
				{
					RequestShape(Feature.Key, false);
				}
				else if (Gap > ForgetCm)
				{
					FAstrosolMeteorState& State = States.FindChecked(Feature.Key);
					if (State.Removed.Num() == 0 && State.Shape)
					{
						State.Actor->ForgetPieces();
						State.Shape.Reset();
					}
				}
			}
		}
	}

	UpdateChunks(Pawn);
	for (auto It = States.CreateIterator(); It; ++It)
	{
		if (Seen.Contains(It.Key()))
		{
			continue;
		}
		if (AAstrosolMeteor* Meteor = It.Value().Actor.Get())
		{
			Meteor->Destroy();
		}
		const uint64 Key = It.Key();
		if (It.Value().Removed.Num() == 0 && !It.Value().bCutting
			&& !WaitingChunks.ContainsByPredicate([Key](const FAstrosolMeteorChunkRecord& Record) { return Record.Key == Key; }))
		{
			It.RemoveCurrent();
		}
	}
}

void UAstrosolMeteorField::CopyForSave(TArray<FAstrosolMinedMeteor>& Mined, TArray<FAstrosolMeteorChunkRecord>& OutChunks) const
{
	for (const TPair<uint64, FAstrosolMeteorState>& Pair : States)
	{
		if (Pair.Value.Removed.Num() > 0)
		{
			FAstrosolMinedMeteor& Meteor = Mined.AddDefaulted_GetRef();
			Meteor.Key = Pair.Key;
			Meteor.Removed = Pair.Value.Removed.Array();
		}
	}
	OutChunks = WaitingChunks;
	for (const TWeakObjectPtr<AAstrosolMeteorChunk>& Weak : Chunks)
	{
		if (const AAstrosolMeteorChunk* Chunk = Weak.Get())
		{
			OutChunks.Add(Chunk->GetRecord());
		}
	}
}

void UAstrosolMeteorField::RestoreFromSave(const TArray<FAstrosolMinedMeteor>& Mined, const TArray<FAstrosolMeteorChunkRecord>& SavedChunks)
{
	for (const TWeakObjectPtr<AAstrosolMeteorChunk>& Weak : Chunks)
	{
		if (AAstrosolMeteorChunk* Chunk = Weak.Get())
		{
			Chunk->Destroy();
		}
	}
	Chunks.Reset();
	// The stream timer brings every meteor back with the saved pieces missing.
	for (TPair<uint64, FAstrosolMeteorState>& Pair : States)
	{
		if (AAstrosolMeteor* Meteor = Pair.Value.Actor.Get())
		{
			Meteor->Destroy();
		}
		Pair.Value.Actor.Reset();
		Pair.Value.Removed.Reset();
		Pair.Value.Loose.Reset();
	}
	for (const FAstrosolMinedMeteor& Meteor : Mined)
	{
		States.FindOrAdd(Meteor.Key).Removed.Append(Meteor.Removed);
	}
	WaitingChunks = SavedChunks;
}
