#include "AstrosolFootprints.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolDropPod.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMiningComponent.h"
#include "AstrosolRockField.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "VoxelWorld.h"

namespace AstrosolFootprints
{
	const TCHAR* MaterialPath = TEXT("/Game/Astrosol/Effects/Footprints/M_Footprint.M_Footprint");

	void SplitKeys(const FString& Raw, TArray<FName>& OutKeys)
	{
		OutKeys.Reset();
		TArray<FString> Parts;
		Raw.ParseIntoArray(Parts, TEXT(","), true);
		for (FString& Part : Parts)
		{
			Part.TrimStartAndEndInline();
			if (!Part.IsEmpty())
			{
				OutKeys.Add(FName(*Part));
			}
		}
		if (OutKeys.Num() == 0)
		{
			OutKeys.Add(FName(TEXT("astrosol:regolith")));
		}
	}

	void DisableDecalsOnActor(AActor* Actor)
	{
		if (!Actor)
		{
			return;
		}
		TArray<UPrimitiveComponent*> Primitives;
		Actor->GetComponents<UPrimitiveComponent>(Primitives);
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			if (Primitive && Primitive->bReceivesDecals)
			{
				Primitive->SetReceivesDecals(false);
			}
		}
	}

	bool HitIsVoxelWorld(const FHitResult& Hit)
	{
		const AActor* Actor = Hit.GetActor();
		return Actor && Actor->IsA(AVoxelWorld::StaticClass());
	}
}

UAstrosolFootprintSubsystem* UAstrosolFootprintSubsystem::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	const UWorld* World = WorldContext->GetWorld();
	return World ? World->GetSubsystem<UAstrosolFootprintSubsystem>() : nullptr;
}

bool UAstrosolFootprintSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAstrosolFootprintSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LoadSettings();
	EnsureMaterial();
	EnsureHost();
	StopReceivingDecals();
}

void UAstrosolFootprintSubsystem::Deinitialize()
{
	StopTimer();
	ClearAll();
	if (Host)
	{
		Host->Destroy();
		Host = nullptr;
		HostRoot = nullptr;
	}
	FreeDecals.Reset();
	Super::Deinitialize();
}

void UAstrosolFootprintSubsystem::LoadSettings()
{
	using AstrosolGameConfig::GetFloat;
	using AstrosolGameConfig::GetInt;
	using AstrosolGameConfig::GetString;

	bEnabled = GetInt(TEXT("footprint_enabled"), 1) != 0;
	LifetimeDays = FMath::Max(GetFloat(TEXT("footprint_lifetime_days"), 1.0f), 0.01f);
	CrispShare = FMath::Clamp(GetFloat(TEXT("footprint_crisp_share"), 0.75f), 0.0f, 0.99f);
	MaxCount = FMath::Clamp(GetInt(TEXT("footprint_max_count"), 1200), 1, 8000);
	ShowRangeCm = FMath::Max(GetFloat(TEXT("footprint_show_range_m"), 60.0f), 1.0f) * 100.0f;
	RefreshSeconds = FMath::Clamp(GetFloat(TEXT("footprint_refresh_seconds"), 0.25f), 0.05f, 2.0f);
	CreatePerRefresh = FMath::Clamp(GetInt(TEXT("footprint_create_per_refresh"), 24), 1, 256);
	EditClearCm = FMath::Max(GetFloat(TEXT("footprint_edit_clear_m"), 1.5f), 0.1f) * 100.0f;
	WidthCm = FMath::Clamp(GetFloat(TEXT("footprint_width_cm"), 14.0f), 4.0f, 40.0f);
	LengthCm = FMath::Clamp(GetFloat(TEXT("footprint_length_cm"), 32.0f), 8.0f, 80.0f);
	DepthCm = FMath::Clamp(GetFloat(TEXT("footprint_depth_cm"), 20.0f), 2.0f, 60.0f);
	MinSpacingCm = FMath::Max(GetFloat(TEXT("footprint_min_spacing_cm"), 10.0f), 0.0f);
	TraceUpCm = FMath::Clamp(GetFloat(TEXT("footprint_trace_up_cm"), 20.0f), 2.0f, 80.0f);
	TraceDownCm = FMath::Clamp(GetFloat(TEXT("footprint_trace_down_cm"), 50.0f), 8.0f, 200.0f);
	AstrosolFootprints::SplitKeys(GetString(TEXT("footprint_materials"), TEXT("astrosol:regolith")), AllowedKeys);
}

void UAstrosolFootprintSubsystem::EnsureMaterial()
{
	if (PrintMaterial)
	{
		return;
	}
	PrintMaterial = LoadObject<UMaterialInterface>(nullptr, AstrosolFootprints::MaterialPath);
	if (!PrintMaterial && !bLoggedMissingMaterial)
	{
		bLoggedMissingMaterial = true;
		AstrosolLogFailure(
			TEXT("AstrosolFootprints material"),
			TEXT("UAstrosolFootprintSubsystem::EnsureMaterial"),
			FString::Printf(TEXT("Missing footprint material %s"), AstrosolFootprints::MaterialPath));
	}
}

void UAstrosolFootprintSubsystem::EnsureHost()
{
	UWorld* World = GetWorld();
	if (!World || Host)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	Host = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Host)
	{
		AstrosolLogFailure(
			TEXT("AstrosolFootprints host"),
			TEXT("UAstrosolFootprintSubsystem::EnsureHost"),
			TEXT("Could not spawn the footprint host actor"));
		return;
	}

	HostRoot = NewObject<USceneComponent>(Host, TEXT("FootprintRoot"));
	HostRoot->SetMobility(EComponentMobility::Movable);
	Host->SetRootComponent(HostRoot);
	HostRoot->RegisterComponent();
	Host->SetActorEnableCollision(false);
	Host->SetActorHiddenInGame(false);
}

void UAstrosolFootprintSubsystem::StopReceivingDecals()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<AAstrosolCharacter> It(World); It; ++It)
	{
		AstrosolFootprints::DisableDecalsOnActor(*It);
	}
	for (TActorIterator<AAstrosolDropPod> It(World); It; ++It)
	{
		AstrosolFootprints::DisableDecalsOnActor(*It);
	}
}

void UAstrosolFootprintSubsystem::StartTimer()
{
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(RefreshTimer))
	{
		return;
	}
	World->GetTimerManager().SetTimer(RefreshTimer, this, &UAstrosolFootprintSubsystem::RefreshPrints, RefreshSeconds, true);
}

void UAstrosolFootprintSubsystem::StopTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
}

float UAstrosolFootprintSubsystem::LifetimeSeconds() const
{
	const float DayMinutes = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("day_length_minutes"), 10.0f), 0.1f);
	return DayMinutes * 60.0f * LifetimeDays;
}

float UAstrosolFootprintSubsystem::OpacityForAge(double AgeSeconds) const
{
	const float Life = LifetimeSeconds();
	if (Life <= 0.0f || AgeSeconds >= Life)
	{
		return 0.0f;
	}
	const float CrispUntil = Life * CrispShare;
	if (AgeSeconds <= CrispUntil)
	{
		return 1.0f;
	}
	const float Fade = Life - CrispUntil;
	return Fade > 0.0f ? FMath::Clamp(1.0f - static_cast<float>((AgeSeconds - CrispUntil) / Fade), 0.0f, 1.0f) : 0.0f;
}

FVector UAstrosolFootprintSubsystem::ViewerLocation() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			return Pawn->GetActorLocation();
		}
	}
	return FVector::ZeroVector;
}

bool UAstrosolFootprintSubsystem::MaterialAllowed(FName Key) const
{
	return !Key.IsNone() && AllowedKeys.Contains(Key);
}

UDecalComponent* UAstrosolFootprintSubsystem::TakeDecal()
{
	EnsureHost();
	if (!Host || !HostRoot)
	{
		return nullptr;
	}
	while (FreeDecals.Num() > 0)
	{
		UDecalComponent* Recycled = FreeDecals.Pop();
		if (Recycled)
		{
			Recycled->SetVisibility(true);
			Recycled->SetHiddenInGame(false);
			return Recycled;
		}
	}

	UDecalComponent* Decal = NewObject<UDecalComponent>(Host);
	Decal->SetMobility(EComponentMobility::Movable);
	Decal->SetupAttachment(HostRoot);
	Decal->RegisterComponent();
	Decal->SetFadeScreenSize(0.0f);
	if (PrintMaterial)
	{
		Decal->SetDecalMaterial(PrintMaterial);
	}
	return Decal;
}

void UAstrosolFootprintSubsystem::RecycleDecal(FAstrosolFootprint& Print)
{
	if (!Print.Decal)
	{
		return;
	}
	Print.Decal->SetVisibility(false);
	Print.Decal->SetHiddenInGame(true);
	FreeDecals.Add(Print.Decal);
	Print.Decal = nullptr;
	Print.ShownOpacity = -1.0f;
}

void UAstrosolFootprintSubsystem::ApplyOpacity(FAstrosolFootprint& Print, float Opacity)
{
	if (!Print.Decal)
	{
		return;
	}
	if (FMath::IsNearlyEqual(Print.ShownOpacity, Opacity, 0.01f))
	{
		return;
	}
	Print.ShownOpacity = Opacity;
	Print.Decal->SetDecalColor(FLinearColor(1.0f, 1.0f, 1.0f, Opacity));
}

void UAstrosolFootprintSubsystem::ShowPrint(FAstrosolFootprint& Print, float Opacity)
{
	EnsureMaterial();
	if (!PrintMaterial)
	{
		return;
	}
	if (!Print.Decal)
	{
		Print.Decal = TakeDecal();
		if (!Print.Decal)
		{
			return;
		}
		Print.Decal->SetDecalMaterial(PrintMaterial);
		// DecalSize is half extents. Texture U runs along Z and V along Y.
		Print.Decal->DecalSize = FVector(DepthCm * 0.5f, LengthCm * 0.5f, WidthCm * 0.5f);
		Print.Decal->SetWorldLocationAndRotation(Print.Location, Print.Rotation);
		Print.Decal->MarkRenderStateDirty();
	}
	ApplyOpacity(Print, Opacity);
}

void UAstrosolFootprintSubsystem::RemovePrintAt(int32 Index)
{
	if (!Prints.IsValidIndex(Index))
	{
		return;
	}
	RecycleDecal(Prints[Index]);
	Prints.RemoveAt(Index);
}

void UAstrosolFootprintSubsystem::PlaceStep(const ACharacter* Walker, const FVector& FootLocation, bool bLeft)
{
	if (!bEnabled)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World || !Walker)
	{
		return;
	}

	LoadSettings();
	if (!bEnabled)
	{
		ClearAll();
		return;
	}

	EnsureMaterial();
	EnsureHost();
	StopReceivingDecals();

	const FVector Start = FootLocation + FVector(0.0, 0.0, TraceUpCm);
	const FVector End = FootLocation - FVector(0.0, 0.0, TraceDownCm);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolFootprint), true, Walker);
	if (Host)
	{
		Params.AddIgnoredActor(Host);
	}

	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)
		|| World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params);
	if (!bHit)
	{
		return;
	}

	if (Cast<AAstrosolDropPod>(Hit.GetActor()))
	{
		return;
	}
	if (UAstrosolRockField* Rocks = UAstrosolRockField::Get(this))
	{
		FAstrosolRockInfo Rock;
		if (Rocks->FindRock(Hit, Rock))
		{
			return;
		}
	}
	if (!AstrosolFootprints::HitIsVoxelWorld(Hit))
	{
		return;
	}

	const AAstrosolCharacter* AstrosolWalker = Cast<AAstrosolCharacter>(Walker);
	UAstrosolMiningComponent* Mining = AstrosolWalker ? AstrosolWalker->GetMining() : nullptr;
	if (!Mining)
	{
		if (!bLoggedMissingMining)
		{
			bLoggedMissingMining = true;
			AstrosolLogFailure(
				TEXT("AstrosolFootprints mining"),
				TEXT("UAstrosolFootprintSubsystem::PlaceStep"),
				TEXT("The walker has no mining component, so the ground material cannot be read"));
		}
		return;
	}

	const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
	const FName Key = Mining->TerrainKeyAt(Hit.ImpactPoint, Normal);
	if (!MaterialAllowed(Key))
	{
		return;
	}

	FVector& Last = bLeft ? LastLeft : LastRight;
	bool& bHasLast = bLeft ? bHasLastLeft : bHasLastRight;
	if (bHasLast && FVector::DistSquared(Hit.ImpactPoint, Last) <= FMath::Square(MinSpacingCm))
	{
		return;
	}

	FVector Forward = Walker->GetActorForwardVector();
	Forward = FVector::VectorPlaneProject(Forward, Normal).GetSafeNormal();
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::VectorPlaneProject(FVector::ForwardVector, Normal).GetSafeNormal();
	}
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::RightVector;
	}

	// Decals project along X. The toe is at the top of the texture, which is local -Y.
	const FRotator Rotation = FRotationMatrix::MakeFromXY(-Normal, -Forward).Rotator();

	while (Prints.Num() >= MaxCount)
	{
		RemovePrintAt(0);
	}

	FAstrosolFootprint Print;
	Print.Location = Hit.ImpactPoint;
	Print.Rotation = Rotation;
	Print.bLeft = bLeft;
	Print.PlacedSeconds = World->GetTimeSeconds();
	Prints.Add(Print);

	Last = Hit.ImpactPoint;
	bHasLast = true;

	const float DistSq = FVector::DistSquared(Print.Location, ViewerLocation());
	if (DistSq <= FMath::Square(ShowRangeCm))
	{
		ShowPrint(Prints.Last(), 1.0f);
	}
	StartTimer();
}

void UAstrosolFootprintSubsystem::NotifyTerrainEdited(const FVector& WorldPoint)
{
	const float RadiusSq = FMath::Square(EditClearCm);
	for (int32 Index = Prints.Num() - 1; Index >= 0; --Index)
	{
		if (FVector::DistSquared(Prints[Index].Location, WorldPoint) <= RadiusSq)
		{
			RemovePrintAt(Index);
		}
	}
	if (Prints.Num() == 0)
	{
		StopTimer();
	}
}

void UAstrosolFootprintSubsystem::ClearAll()
{
	for (FAstrosolFootprint& Print : Prints)
	{
		RecycleDecal(Print);
	}
	Prints.Reset();
	bHasLastLeft = false;
	bHasLastRight = false;
	StopTimer();
}

void UAstrosolFootprintSubsystem::RefreshPrints()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	LoadSettings();
	if (!bEnabled)
	{
		ClearAll();
		return;
	}

	StopReceivingDecals();

	const double Now = World->GetTimeSeconds();
	const FVector Viewer = ViewerLocation();
	const float RangeSq = FMath::Square(ShowRangeCm);
	int32 Created = 0;

	for (int32 Index = Prints.Num() - 1; Index >= 0; --Index)
	{
		FAstrosolFootprint& Print = Prints[Index];
		const float Opacity = OpacityForAge(Now - Print.PlacedSeconds);
		if (Opacity <= 0.0f)
		{
			RemovePrintAt(Index);
			continue;
		}

		const bool bNear = FVector::DistSquared(Print.Location, Viewer) <= RangeSq;
		if (!bNear)
		{
			RecycleDecal(Print);
			continue;
		}

		if (!Print.Decal)
		{
			if (Created >= CreatePerRefresh)
			{
				continue;
			}
			ShowPrint(Print, Opacity);
			if (Print.Decal)
			{
				++Created;
			}
		}
		else
		{
			ApplyOpacity(Print, Opacity);
		}
	}

	if (Prints.Num() == 0)
	{
		StopTimer();
	}
}
