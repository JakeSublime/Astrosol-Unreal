#include "AstrosolDevTools.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolDropPod.h"
#include "AstrosolFootprints.h"
#include "AstrosolGameConfig.h"
#include "AstrosolHudWidget.h"
#include "AstrosolJumpJetComponent.h"
#include "AstrosolMiningComponent.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolMoonInvoker.h"
#include "AstrosolShelter.h"
#include "AstrosolSkyRig.h"
#include "AstrosolSuitComponent.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolTerrainCoverage.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VoxelRender/VoxelProceduralMeshComponent.h"
#include "VoxelData/VoxelData.h"
#include "VoxelTools/VoxelDataTools.h"
#include "VoxelWorld.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelVector.h"

namespace AstrosolDevToolsPrivate
{
	constexpr float CapsulePadCm = 4.0f;
	constexpr float UnstickStepCm = 50.0f;
	constexpr float UnstickMaxCm = 3200.0f;
	constexpr float SurfacePadCm = 50.0f;
	constexpr int32 PlayChunkVoxels = 32;

	float FiniteOr(float Value, float Fallback, const TCHAR* Record, const TCHAR* Where)
	{
		if (!FMath::IsFinite(Value))
		{
			AstrosolLogFailure(Record, Where, FString::Printf(TEXT("Value %.3f is not finite; using %.3f"), Value, Fallback));
			return Fallback;
		}
		return Value;
	}

	int32 FloorDiv(int32 Value, int32 Divisor)
	{
		const int32 Used = FMath::Max(Divisor, 1);
		const int32 Quot = Value / Used;
		const int32 Rem = Value % Used;
		return (Rem != 0 && ((Rem < 0) != (Used < 0))) ? Quot - 1 : Quot;
	}

	FColor LodColor(int32 LOD)
	{
		switch (FMath::Clamp(LOD, 0, 5))
		{
		case 0: return FColor(80, 220, 90);
		case 1: return FColor(70, 200, 220);
		case 2: return FColor(230, 210, 60);
		case 3: return FColor(230, 140, 40);
		case 4: return FColor(220, 70, 70);
		default: return FColor(180, 80, 220);
		}
	}

	const FAstrosolMoonGeneratorInstance* MoonGenerator(AVoxelWorld* VoxelWorld)
	{
		if (!VoxelWorld || !VoxelWorld->IsCreated())
		{
			return nullptr;
		}
		const TVoxelSharedRef<FVoxelGeneratorInstance> Instance = VoxelWorld->GetData().Generator;
		if (!Instance->Class || !Instance->Class->IsChildOf(UAstrosolMoonGenerator::StaticClass()))
		{
			return nullptr;
		}
		return &static_cast<const FAstrosolMoonGeneratorInstance&>(Instance.Get());
	}

	bool InsideSolid(AVoxelWorld* VoxelWorld, const FVector& WorldCm)
	{
		if (!VoxelWorld || !VoxelWorld->IsCreated())
		{
			return false;
		}
		float Density = 1.0f;
		UVoxelDataTools::GetValue(Density, VoxelWorld, VoxelWorld->GlobalToLocal(WorldCm, EVoxelWorldCoordinatesRounding::RoundToNearest));
		return Density <= 0.0f;
	}

	bool FindVoxelGround(UWorld* World, const AAstrosolCharacter& Character, FHitResult& OutHit)
	{
		const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
		const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 96.0f;
		float TraceDownCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_collision_range_m"), 40.0f), 8.0f) * 100.0f;
		TraceDownCm = FMath::Max(TraceDownCm, 3200.0f);

		const FVector Start = Character.GetActorLocation();
		const FVector End = Start - FVector(0.0f, 0.0f, HalfHeight + TraceDownCm);
		const FCollisionShape Shape = Capsule
			? Capsule->GetCollisionShape()
			: FCollisionShape::MakeCapsule(42.0f, HalfHeight);
		const FQuat Rot = Capsule ? Capsule->GetComponentQuat() : FQuat::Identity;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolDevTeleportHold), false, &Character);
		Params.bFindInitialOverlaps = true;

		for (int32 Attempt = 0; Attempt < 8; ++Attempt)
		{
			TArray<FHitResult> Hits;
			for (const ECollisionChannel Channel : { ECC_Pawn, ECC_WorldStatic, ECC_Visibility })
			{
				TArray<FHitResult> ChannelHits;
				World->SweepMultiByChannel(ChannelHits, Start, End, Rot, Channel, Shape, Params);
				Hits.Append(ChannelHits);
			}

			bool bIgnoredOther = false;
			for (const FHitResult& Hit : Hits)
			{
				if (!Hit.bBlockingHit && !Hit.bStartPenetrating)
				{
					continue;
				}
				if (Cast<UVoxelProceduralMeshComponent>(Hit.GetComponent()))
				{
					OutHit = Hit;
					return true;
				}
				if (UPrimitiveComponent* Other = Hit.GetComponent())
				{
					Params.AddIgnoredComponent(Other);
					bIgnoredOther = true;
				}
			}
			if (!bIgnoredOther)
			{
				break;
			}
		}
		return false;
	}
}

UAstrosolDevToolsComponent::UAstrosolDevToolsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

UAstrosolDevToolsComponent::~UAstrosolDevToolsComponent() = default;

UAstrosolDevToolsComponent* UAstrosolDevToolsComponent::Get(const AActor* Owner)
{
	return Owner ? Owner->FindComponentByClass<UAstrosolDevToolsComponent>() : nullptr;
}

AAstrosolCharacter* UAstrosolDevToolsComponent::Character() const
{
	return Cast<AAstrosolCharacter>(GetOwner());
}

AAstrosolSkyRig* UAstrosolDevToolsComponent::FindSky() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

AVoxelWorld* UAstrosolDevToolsComponent::FindVoxelWorld() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AVoxelWorld> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void UAstrosolDevToolsComponent::ReadConfig()
{
	MinFlySpeed = FMath::Max(AstrosolDevToolsPrivate::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("debug_fly_min_speed"), 2.0f), 2.0f,
		TEXT("AstrosolDevTools fly min"), TEXT("UAstrosolDevToolsComponent::ReadConfig")), 0.1f);
	MaxFlySpeed = FMath::Max(AstrosolDevToolsPrivate::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("debug_fly_max_speed"), 100.0f), 100.0f,
		TEXT("AstrosolDevTools fly max"), TEXT("UAstrosolDevToolsComponent::ReadConfig")), MinFlySpeed);
	FlySpeed = FMath::Clamp(AstrosolDevToolsPrivate::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("debug_fly_speed"), 8.0f), 8.0f,
		TEXT("AstrosolDevTools fly speed"), TEXT("UAstrosolDevToolsComponent::ReadConfig")), MinFlySpeed, MaxFlySpeed);
	FlyBoost = FMath::Max(AstrosolDevToolsPrivate::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("debug_fly_boost"), 2.5f), 2.5f,
		TEXT("AstrosolDevTools fly boost"), TEXT("UAstrosolDevToolsComponent::ReadConfig")), 1.0f);
	ChunkGridRangeM = FMath::Max(AstrosolDevToolsPrivate::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("debug_chunk_grid_range_m"), 100.0f), 100.0f,
		TEXT("AstrosolDevTools chunk range"), TEXT("UAstrosolDevToolsComponent::ReadConfig")), 16.0f);
	ChunkGridMaxBoxes = FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("debug_chunk_grid_max_boxes"), 256), 8, 1024);
	HoldTimeoutSeconds = FMath::Max(AstrosolDevToolsPrivate::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("debug_teleport_hold_timeout"), 8.0f), 8.0f,
		TEXT("AstrosolDevTools hold timeout"), TEXT("UAstrosolDevToolsComponent::ReadConfig")), 0.5f);
	TimerSeconds = FMath::Max(AstrosolDevToolsPrivate::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("debug_timer_s"), 0.25f), 0.25f,
		TEXT("AstrosolDevTools timer"), TEXT("UAstrosolDevToolsComponent::ReadConfig")), 0.05f);
}

void UAstrosolDevToolsComponent::BeginPlay()
{
	Super::BeginPlay();
	ReadConfig();
	DisableEngineWireframeBind();
	SetComponentTickEnabled(false);
}

void UAstrosolDevToolsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed && !FMath::IsNearlyEqual(GetGameSpeed(), 1.0f))
	{
		SetGameSpeed(1.0f);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	bTimerRunning = false;
	Coverage.Reset();
	Super::EndPlay(EndPlayReason);
}

void UAstrosolDevToolsComponent::DisableEngineWireframeBind()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	APlayerController* PlayerController = OwnerCharacter ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
	if (!PlayerController || !PlayerController->PlayerInput)
	{
		return;
	}

	PlayerController->PlayerInput->DebugExecBindings.RemoveAll([](const FKeyBind& Bind)
	{
		return Bind.Key == EKeys::F1 && Bind.Command.Contains(TEXT("viewmode wireframe"));
	});
}

bool UAstrosolDevToolsComponent::ConsumeIgnoreFallDamage()
{
	if (!bIgnoreNextFallDamage)
	{
		return false;
	}
	bIgnoreNextFallDamage = false;
	return true;
}

bool UAstrosolDevToolsComponent::CanUseCheats(const TCHAR* Action) const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		Status = FString::Printf(TEXT("%s refused: no character"), Action);
		return false;
	}
	if (OwnerCharacter->IsSpawnHeld())
	{
		Status = FString::Printf(TEXT("%s refused: spawn hold"), Action);
		return false;
	}
	if (OwnerCharacter->IsInDropPod())
	{
		Status = FString::Printf(TEXT("%s refused: in the drop pod"), Action);
		return false;
	}
	return true;
}

bool UAstrosolDevToolsComponent::MenuBlocksFlyInput() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	return OwnerCharacter && (OwnerCharacter->IsInventoryOpen() || OwnerCharacter->IsCheatMenuOpen());
}

void UAstrosolDevToolsComponent::SetFlySpeed(float MetersPerSecond)
{
	FlySpeed = FMath::Clamp(
		AstrosolDevToolsPrivate::FiniteOr(MetersPerSecond, FlySpeed, TEXT("AstrosolDevTools fly speed"), TEXT("UAstrosolDevToolsComponent::SetFlySpeed")),
		MinFlySpeed,
		MaxFlySpeed);
	Status = FString::Printf(TEXT("Fly speed %.1f m/s"), FlySpeed);
}

void UAstrosolDevToolsComponent::ApplyFlyMovement()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	UCapsuleComponent* Capsule = OwnerCharacter ? OwnerCharacter->GetCapsuleComponent() : nullptr;
	if (!Movement || !Capsule)
	{
		AstrosolLogFailure(
			TEXT("AstrosolDevTools fly movement"),
			TEXT("UAstrosolDevToolsComponent::ApplyFlyMovement"),
			TEXT("Character movement or capsule is missing"));
		return;
	}

	SavedGravityScale = Movement->GravityScale;
	SavedMaxFlySpeed = Movement->MaxFlySpeed;
	SavedBrakingFlying = Movement->BrakingDecelerationFlying;
	SavedCollision = Capsule->GetCollisionEnabled();
	Movement->GravityScale = 0.0f;
	Movement->MaxFlySpeed = FlySpeed * 100.0f;
	Movement->BrakingDecelerationFlying = 4000.0f;
	Movement->StopMovementImmediately();
	Movement->SetMovementMode(MOVE_Flying);
	Capsule->SetCollisionEnabled(bNoclip ? ECollisionEnabled::NoCollision : SavedCollision);
	OwnerCharacter->bPressedJump = false;
	if (UAstrosolJumpJetComponent* Jet = OwnerCharacter->GetJumpJet())
	{
		bJetWasOn = Jet->IsOn();
		if (bJetWasOn)
		{
			Jet->Toggle();
		}
		Jet->JumpReleased();
		Jet->NotifyAirborne(false);
	}
}

void UAstrosolDevToolsComponent::RestoreWalkMovement()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	UCapsuleComponent* Capsule = OwnerCharacter ? OwnerCharacter->GetCapsuleComponent() : nullptr;
	if (!Movement || !Capsule)
	{
		return;
	}

	Capsule->SetCollisionEnabled(SavedCollision == ECollisionEnabled::NoCollision
		? ECollisionEnabled::QueryAndPhysics
		: SavedCollision);
	Movement->GravityScale = SavedGravityScale > 0.0f ? SavedGravityScale : 1.0f;
	Movement->MaxFlySpeed = SavedMaxFlySpeed;
	Movement->BrakingDecelerationFlying = SavedBrakingFlying;
	Movement->StopMovementImmediately();
	Movement->SetMovementMode(MOVE_Falling);
	if (bJetWasOn)
	{
		if (UAstrosolJumpJetComponent* Jet = OwnerCharacter->GetJumpJet())
		{
			if (!Jet->IsOn())
			{
				Jet->Toggle();
			}
		}
		bJetWasOn = false;
	}
}

void UAstrosolDevToolsComponent::SetFlying(bool bOn)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		Status = TEXT("Fly refused: no character");
		return;
	}

	if (bOn)
	{
		if (bFlying)
		{
			return;
		}
		if (!CanUseCheats(TEXT("Fly")))
		{
			return;
		}
		if (OwnerCharacter->IsFallDamageLocked())
		{
			Status = TEXT("Fly refused: fall reaction");
			return;
		}
		if (bHoldForGround)
		{
			Status = TEXT("Fly refused: still waiting for ground");
			return;
		}
		bIgnoreNextFallDamage = false;
		bFlying = true;
		ApplyFlyMovement();
		SetComponentTickEnabled(true);
		Status = TEXT("Fly on");
		return;
	}

	if (!bFlying)
	{
		bNoclip = false;
		return;
	}

	const bool bWasNoclip = bNoclip;
	bFlying = false;
	bNoclip = false;
	SetComponentTickEnabled(false);
	RestoreWalkMovement();
	bIgnoreNextFallDamage = true;
	if (bWasNoclip && CapsuleStuckInTerrain())
	{
		if (!TryUnstickFromTerrain())
		{
			bHoldForUnstick = true;
			BeginGroundHold(TEXT("noclip exit"));
			Status = TEXT("Fly off; holding until clear of terrain");
			RefreshTimerState();
			return;
		}
	}
	Status = TEXT("Fly off");
}

void UAstrosolDevToolsComponent::SetNoclip(bool bOn)
{
	if (bOn)
	{
		if (!bFlying)
		{
			SetFlying(true);
			if (!bFlying)
			{
				return;
			}
		}
		bNoclip = true;
		if (AAstrosolCharacter* OwnerCharacter = Character())
		{
			if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
			{
				Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
		}
		Status = TEXT("Noclip on");
		return;
	}

	if (!bNoclip)
	{
		return;
	}
	bNoclip = false;
	if (AAstrosolCharacter* OwnerCharacter = Character())
	{
		if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(SavedCollision == ECollisionEnabled::NoCollision
				? ECollisionEnabled::QueryAndPhysics
				: SavedCollision);
		}
	}
	if (CapsuleStuckInTerrain())
	{
		if (!TryUnstickFromTerrain())
		{
			bHoldForUnstick = true;
			BeginGroundHold(TEXT("noclip"));
			Status = TEXT("Noclip off; holding until clear of terrain");
			RefreshTimerState();
			return;
		}
	}
	Status = TEXT("Noclip off");
}

void UAstrosolDevToolsComponent::TickFly(float DeltaTime)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	APlayerController* PlayerController = OwnerCharacter ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
	if (!OwnerCharacter || !Movement || !PlayerController)
	{
		return;
	}

	if (OwnerCharacter->IsSpawnHeld() || OwnerCharacter->IsInDropPod() || OwnerCharacter->IsFallDamageLocked())
	{
		SetFlying(false);
		return;
	}

	if (Movement->MovementMode != MOVE_Flying)
	{
		Movement->SetMovementMode(MOVE_Flying);
	}
	Movement->GravityScale = 0.0f;

	if (MenuBlocksFlyInput() || bHoldForGround || bHoldForUnstick)
	{
		Movement->StopMovementImmediately();
		return;
	}

	const FRotator Yaw(0.0f, PlayerController->GetControlRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	FVector Wish = FVector::ZeroVector;
	if (PlayerController->IsInputKeyDown(AstrosolGameConfig::GetBind(TEXT("move_forward"), EKeys::W)))
	{
		Wish += Forward;
	}
	if (PlayerController->IsInputKeyDown(AstrosolGameConfig::GetBind(TEXT("move_back"), EKeys::S)))
	{
		Wish -= Forward;
	}
	if (PlayerController->IsInputKeyDown(AstrosolGameConfig::GetBind(TEXT("move_right"), EKeys::D)))
	{
		Wish += Right;
	}
	if (PlayerController->IsInputKeyDown(AstrosolGameConfig::GetBind(TEXT("move_left"), EKeys::A)))
	{
		Wish -= Right;
	}
	if (PlayerController->IsInputKeyDown(AstrosolGameConfig::GetBind(TEXT("jump"), EKeys::SpaceBar)))
	{
		Wish += FVector::UpVector;
	}
	if (PlayerController->IsInputKeyDown(AstrosolGameConfig::GetBind(TEXT("fly_down"), EKeys::LeftControl)))
	{
		Wish -= FVector::UpVector;
	}

	float SpeedCms = FlySpeed * 100.0f;
	if (PlayerController->IsInputKeyDown(AstrosolGameConfig::GetBind(TEXT("sprint"), EKeys::LeftShift)))
	{
		SpeedCms *= FlyBoost;
	}
	Movement->MaxFlySpeed = SpeedCms;
	if (!Wish.IsNearlyZero())
	{
		Wish.Normalize();
		// Flying brakes hard without input, so feed input as well as speed.
		Movement->AddInputVector(Wish, true);
		Movement->Velocity = Wish * SpeedCms;
	}
	else
	{
		Movement->StopMovementImmediately();
	}
	(void)DeltaTime;
}

void UAstrosolDevToolsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bFlying)
	{
		TickFly(DeltaTime);
	}
}

void UAstrosolDevToolsComponent::RefreshTimerState()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const bool bNeed = bChunkGrid || bInfo || bHoldForGround || bHoldForUnstick;
	if (bNeed && !bTimerRunning)
	{
		World->GetTimerManager().SetTimer(RefreshTimer, this, &UAstrosolDevToolsComponent::OnRefreshTimer, TimerSeconds, true);
		bTimerRunning = true;
	}
	else if (!bNeed && bTimerRunning)
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
		bTimerRunning = false;
	}
}

void UAstrosolDevToolsComponent::OnRefreshTimer()
{
	if (bHoldForGround || bHoldForUnstick)
	{
		TickGroundHold();
	}
	if (bChunkGrid)
	{
		DrawChunkGrid();
	}
	if (bInfo)
	{
		PushInfoOverlay();
	}
	RefreshTimerState();
}

float UAstrosolDevToolsComponent::GetClockHours() const
{
	const AAstrosolSkyRig* Sky = FindSky();
	return Sky ? Sky->GetClockHours() : 0.0f;
}

void UAstrosolDevToolsComponent::SetClockHours(float Hours)
{
	AAstrosolSkyRig* Sky = FindSky();
	if (!Sky)
	{
		Status = TEXT("Clock refused: sky rig missing");
		AstrosolLogFailure(TEXT("AstrosolDevTools clock"), TEXT("UAstrosolDevToolsComponent::SetClockHours"), TEXT("Sky rig is missing"));
		return;
	}
	Sky->SetClockHours(Hours);
	Status = FString::Printf(TEXT("Clock %s"), *Sky->GetClockText());
}

FString UAstrosolDevToolsComponent::GetClockText() const
{
	const AAstrosolSkyRig* Sky = FindSky();
	return Sky ? Sky->GetClockText() : FString(TEXT("--:--"));
}

float UAstrosolDevToolsComponent::GetSkySpeed() const
{
	const AAstrosolSkyRig* Sky = FindSky();
	return Sky ? Sky->GetSkySpeed() : 1.0f;
}

void UAstrosolDevToolsComponent::SetSkySpeed(float Multiplier)
{
	AAstrosolSkyRig* Sky = FindSky();
	if (!Sky)
	{
		Status = TEXT("Sky speed refused: sky rig missing");
		return;
	}
	const float MinSpeed = AstrosolGameConfig::GetFloat(TEXT("debug_sky_speed_min"), 0.0f);
	const float MaxSpeed = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("debug_sky_speed_max"), 100.0f), MinSpeed);
	Sky->SetSkySpeed(FMath::Clamp(Multiplier, MinSpeed, MaxSpeed));
	Status = FString::Printf(TEXT("Sky speed %.2f"), Sky->GetSkySpeed());
}

FVector UAstrosolDevToolsComponent::GetPositionMeters() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	return OwnerCharacter ? OwnerCharacter->GetActorLocation() / 100.0f : FVector::ZeroVector;
}

void UAstrosolDevToolsComponent::RefreshStreaming()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return;
	}
	TArray<UAstrosolMoonInvokerComponent*> Invokers;
	OwnerCharacter->GetComponents<UAstrosolMoonInvokerComponent>(Invokers);
	for (UAstrosolMoonInvokerComponent* Invoker : Invokers)
	{
		if (Invoker)
		{
			Invoker->RefreshInvoker();
		}
	}
}

bool UAstrosolDevToolsComponent::VoxelGroundReady() const
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UWorld* World = GetWorld();
	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	if (!OwnerCharacter || !World || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		return false;
	}
	FHitResult Hit;
	return AstrosolDevToolsPrivate::FindVoxelGround(World, *OwnerCharacter, Hit);
}

bool UAstrosolDevToolsComponent::CapsuleStuckInTerrain() const
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UWorld* World = GetWorld();
	UCapsuleComponent* Capsule = OwnerCharacter ? OwnerCharacter->GetCapsuleComponent() : nullptr;
	if (!OwnerCharacter || !World || !Capsule)
	{
		return false;
	}

	// Deep inside rock there is no collision mesh to overlap.
	if (AstrosolDevToolsPrivate::InsideSolid(FindVoxelWorld(), Capsule->GetComponentLocation()))
	{
		return true;
	}

	const ECollisionEnabled::Type Previous = Capsule->GetCollisionEnabled();
	if (Previous == ECollisionEnabled::NoCollision)
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolDevUnstick), false, OwnerCharacter);
	const bool bStuck = World->OverlapBlockingTestByChannel(
		Capsule->GetComponentLocation(),
		Capsule->GetComponentQuat(),
		ECC_WorldStatic,
		Capsule->GetCollisionShape(),
		Params)
		|| World->OverlapBlockingTestByChannel(
			Capsule->GetComponentLocation(),
			Capsule->GetComponentQuat(),
			ECC_Pawn,
			Capsule->GetCollisionShape(),
			Params);

	if (Previous == ECollisionEnabled::NoCollision)
	{
		Capsule->SetCollisionEnabled(Previous);
	}
	return bStuck;
}

bool UAstrosolDevToolsComponent::TryUnstickFromTerrain()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return false;
	}
	const FVector Start = OwnerCharacter->GetActorLocation();
	for (float Up = AstrosolDevToolsPrivate::UnstickStepCm; Up <= AstrosolDevToolsPrivate::UnstickMaxCm; Up += AstrosolDevToolsPrivate::UnstickStepCm)
	{
		OwnerCharacter->SetActorLocation(Start + FVector(0.0f, 0.0f, Up), false, nullptr, ETeleportType::TeleportPhysics);
		if (!CapsuleStuckInTerrain())
		{
			RefreshStreaming();
			return true;
		}
	}
	OwnerCharacter->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);

	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	const FAstrosolMoonGeneratorInstance* Generator = AstrosolDevToolsPrivate::MoonGenerator(VoxelWorld);
	if (VoxelWorld && Generator)
	{
		const FVoxelVector Local = VoxelWorld->GlobalToLocalFloat(Start);
		const float SurfaceZ = Generator->SampleHeightUncached(Local.X, Local.Y);
		const float HalfHeight = OwnerCharacter->GetCapsuleComponent()
			? OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
			: 96.0f;
		const FVector Surface = VoxelWorld->LocalToGlobalFloat(FVoxelVector(Local.X, Local.Y, SurfaceZ));
		OwnerCharacter->SetActorLocation(
			FVector(Start.X, Start.Y, Surface.Z + HalfHeight + AstrosolDevToolsPrivate::SurfacePadCm),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
		RefreshStreaming();
		return !CapsuleStuckInTerrain();
	}
	return false;
}

void UAstrosolDevToolsComponent::BeginGroundHold(const TCHAR* Why)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (Movement)
	{
		if (!bFlying && !bHoldForGround && Movement->GravityScale > 0.0f)
		{
			SavedGravityScale = Movement->GravityScale;
		}
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		Movement->GravityScale = 0.0f;
	}
	bHoldForGround = true;
	bIgnoreNextFallDamage = true;
	if (UWorld* World = GetWorld())
	{
		HoldStartSeconds = World->GetTimeSeconds();
	}
	RefreshStreaming();
	Status = FString::Printf(TEXT("%s: waiting for voxel collision"), Why);
	RefreshTimerState();
}

void UAstrosolDevToolsComponent::TickGroundHold()
{
	UWorld* World = GetWorld();
	const float Held = (World && HoldStartSeconds >= 0.0f) ? World->GetTimeSeconds() - HoldStartSeconds : 0.0f;
	const bool bReady = bHoldForUnstick ? !CapsuleStuckInTerrain() && VoxelGroundReady() : VoxelGroundReady();
	if (bReady)
	{
		FinishGroundHold(false);
		return;
	}
	if (Held >= HoldTimeoutSeconds)
	{
		AstrosolLogFailure(
			TEXT("AstrosolDevTools teleport hold"),
			TEXT("UAstrosolDevToolsComponent::TickGroundHold"),
			FString::Printf(TEXT("Voxel collision was still missing after %.2f s"), Held));
		FinishGroundHold(true);
	}
}

void UAstrosolDevToolsComponent::FinishGroundHold(bool bTimedOut)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	bHoldForGround = false;
	bHoldForUnstick = false;
	HoldStartSeconds = -1.0f;
	if (Movement)
	{
		if (bFlying)
		{
			Movement->SetMovementMode(MOVE_Flying);
			Movement->GravityScale = 0.0f;
		}
		else
		{
			Movement->SetMovementMode(MOVE_Falling);
			Movement->GravityScale = SavedGravityScale > 0.0f ? SavedGravityScale : 1.0f;
		}
	}
	bIgnoreNextFallDamage = !bFlying;
	Status = bTimedOut
		? TEXT("Hold timed out; released without voxel collision")
		: TEXT("Arrived; voxel collision ready");
	RefreshTimerState();
}

bool UAstrosolDevToolsComponent::PlacePlayer(const FVector& WorldCm, const TCHAR* Why)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		Status = FString::Printf(TEXT("%s refused: no character"), Why);
		return false;
	}
		FVector Target = WorldCm;
	if (!bNoclip)
	{
		AVoxelWorld* VoxelWorld = FindVoxelWorld();
		// Typed coordinates must be open air. The fixed destinations may sit a little low.
		const int32 Steps = FCString::Strcmp(Why, TEXT("Teleport")) == 0 ? 0 : 16;
		for (int32 Step = 0; Step < Steps && AstrosolDevToolsPrivate::InsideSolid(VoxelWorld, Target); ++Step)
		{
			Target.Z += AstrosolDevToolsPrivate::UnstickStepCm;
		}
		if (AstrosolDevToolsPrivate::InsideSolid(VoxelWorld, Target))
		{
			Status = FString::Printf(TEXT("%s refused: that spot is inside solid ground"), Why);
			return false;
		}
	}
	OwnerCharacter->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
	if (bFlying)
	{
		RefreshStreaming();
		Status = FString::Printf(TEXT("%s done"), Why);
		return true;
	}
	BeginGroundHold(Why);
	return true;
}

bool UAstrosolDevToolsComponent::TeleportTo(const FVector& Meters)
{
	if (!CanUseCheats(TEXT("Teleport")))
	{
		return false;
	}
	if (!FMath::IsFinite(Meters.X) || !FMath::IsFinite(Meters.Y) || !FMath::IsFinite(Meters.Z))
	{
		Status = TEXT("Teleport refused: coordinates are not finite");
		return false;
	}
	return PlacePlayer(Meters * 100.0f, TEXT("Teleport"));
}

bool UAstrosolDevToolsComponent::TeleportToDropPod()
{
	if (!CanUseCheats(TEXT("Drop pod teleport")))
	{
		return false;
	}
	UWorld* World = GetWorld();
	AAstrosolDropPod* Pod = nullptr;
	if (World)
	{
		for (TActorIterator<AAstrosolDropPod> It(World); It; ++It)
		{
			Pod = *It;
			break;
		}
	}
	if (!Pod)
	{
		Status = TEXT("Drop pod teleport refused: no drop pod");
		return false;
	}

	AAstrosolCharacter* OwnerCharacter = Character();
	const float HalfHeight = OwnerCharacter && OwnerCharacter->GetCapsuleComponent()
		? OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 96.0f;
	const FVector Outside = Pod->GetExitGround() + FVector(0.0, 0.0, HalfHeight + 50.0f);
	return PlacePlayer(Outside, TEXT("Drop pod teleport"));
}

bool UAstrosolDevToolsComponent::TeleportToSurface()
{
	if (!CanUseCheats(TEXT("Surface teleport")))
	{
		return false;
	}
	AAstrosolCharacter* OwnerCharacter = Character();
	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	const FAstrosolMoonGeneratorInstance* Generator = AstrosolDevToolsPrivate::MoonGenerator(VoxelWorld);
	if (!OwnerCharacter || !VoxelWorld || !Generator)
	{
		Status = TEXT("Surface teleport refused: terrain generator missing");
		AstrosolLogFailure(
			TEXT("AstrosolDevTools surface"),
			TEXT("UAstrosolDevToolsComponent::TeleportToSurface"),
			TEXT("Voxel world or moon generator is missing"));
		return false;
	}

	const FVoxelVector Local = VoxelWorld->GlobalToLocalFloat(OwnerCharacter->GetActorLocation());
	const float SurfaceZ = Generator->SampleHeightUncached(Local.X, Local.Y);
	const float HalfHeight = OwnerCharacter->GetCapsuleComponent()
		? OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 96.0f;
	const FVector Surface = VoxelWorld->LocalToGlobalFloat(FVoxelVector(Local.X, Local.Y, SurfaceZ));
	return PlacePlayer(
		FVector(OwnerCharacter->GetActorLocation().X, OwnerCharacter->GetActorLocation().Y, Surface.Z + HalfHeight + AstrosolDevToolsPrivate::SurfacePadCm),
		TEXT("Surface teleport"));
}

void UAstrosolDevToolsComponent::SaveSpot()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		Status = TEXT("Save spot refused: no character");
		return;
	}
	SavedSpot = OwnerCharacter->GetActorLocation();
	bHasSavedSpot = true;
	Status = TEXT("Spot saved");
}

bool UAstrosolDevToolsComponent::ReturnToSavedSpot()
{
	if (!bHasSavedSpot)
	{
		Status = TEXT("Return refused: no saved spot");
		return false;
	}
	if (!CanUseCheats(TEXT("Return")))
	{
		return false;
	}
	return PlacePlayer(SavedSpot, TEXT("Return"));
}

int32 UAstrosolDevToolsComponent::GetWorldSeed() const
{
	return AstrosolGameConfig::GetWorldSeed();
}

void UAstrosolDevToolsComponent::CopyWorldSeed()
{
	const int32 Seed = GetWorldSeed();
	FPlatformApplicationMisc::ClipboardCopy(*FString::FromInt(Seed));
	Status = FString::Printf(TEXT("Copied seed %d"), Seed);
}

void UAstrosolDevToolsComponent::SetChunkGridShown(bool bOn)
{
	bChunkGrid = bOn;
	if (bChunkGrid)
	{
		if (!Coverage)
		{
			Coverage = MakeShared<FAstrosolTerrainCoverage>();
		}
		DrawChunkGrid();
		Status = TEXT("Chunk grid on");
	}
	else
	{
		Status = TEXT("Chunk grid off");
	}
	RefreshTimerState();
}

void UAstrosolDevToolsComponent::DrawChunkGrid()
{
	UWorld* World = GetWorld();
	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	AAstrosolCharacter* OwnerCharacter = Character();
	if (!World || !VoxelWorld || !VoxelWorld->IsCreated() || !OwnerCharacter)
	{
		return;
	}
	if (!Coverage)
	{
		Coverage = MakeShared<FAstrosolTerrainCoverage>();
	}
	Coverage->Refresh(VoxelWorld);
	if (!Coverage->IsAvailable())
	{
		return;
	}

	TArray<FAstrosolTerrainCoverage::FChunk> Chunks;
	Coverage->GetCoveredChunks(Chunks);

	const FVector Player = OwnerCharacter->GetActorLocation();
	const float RangeCm = ChunkGridRangeM * 100.0f;
	const float Life = TimerSeconds + 0.05f;
	int32 Drawn = 0;
	for (const FAstrosolTerrainCoverage::FChunk& Chunk : Chunks)
	{
		const FVector Min = VoxelWorld->LocalToGlobal(FIntVector(Chunk.MinX, Chunk.MinY, Chunk.MinZ));
		const FVector Max = VoxelWorld->LocalToGlobal(FIntVector(Chunk.MinX + Chunk.Size, Chunk.MinY + Chunk.Size, Chunk.MinZ + Chunk.Size));
		const FVector Center = (Min + Max) * 0.5f;
		if (FVector::DistSquared(Center, Player) > FMath::Square(RangeCm + (Max - Min).Size() * 0.5f))
		{
			continue;
		}
		if (Drawn >= ChunkGridMaxBoxes)
		{
			break;
		}
		// Most box edges run underground, so draw them through the terrain.
		DrawDebugBox(World, Center, (Max - Min) * 0.5f, AstrosolDevToolsPrivate::LodColor(Chunk.LOD), false, Life, SDPG_Foreground, 4.0f);
		++Drawn;
	}

	const FVoxelVector Local = VoxelWorld->GlobalToLocalFloat(Player);
	const int32 ChunkX = AstrosolDevToolsPrivate::FloorDiv(FMath::FloorToInt(Local.X), AstrosolDevToolsPrivate::PlayChunkVoxels) * AstrosolDevToolsPrivate::PlayChunkVoxels;
	const int32 ChunkY = AstrosolDevToolsPrivate::FloorDiv(FMath::FloorToInt(Local.Y), AstrosolDevToolsPrivate::PlayChunkVoxels) * AstrosolDevToolsPrivate::PlayChunkVoxels;
	const int32 ChunkZ = AstrosolDevToolsPrivate::FloorDiv(FMath::FloorToInt(Local.Z), AstrosolDevToolsPrivate::PlayChunkVoxels) * AstrosolDevToolsPrivate::PlayChunkVoxels;
	const FVector PlayMin = VoxelWorld->LocalToGlobal(FIntVector(ChunkX, ChunkY, ChunkZ));
	const FVector PlayMax = VoxelWorld->LocalToGlobal(FIntVector(
		ChunkX + AstrosolDevToolsPrivate::PlayChunkVoxels,
		ChunkY + AstrosolDevToolsPrivate::PlayChunkVoxels,
		ChunkZ + AstrosolDevToolsPrivate::PlayChunkVoxels));
	DrawDebugBox(World, (PlayMin + PlayMax) * 0.5f, (PlayMax - PlayMin) * 0.5f, FColor::White, false, Life, SDPG_Foreground, 10.0f);
}

void UAstrosolDevToolsComponent::SetInfoShown(bool bOn)
{
	bInfo = bOn;
	if (bInfo)
	{
		PushInfoOverlay();
		Status = TEXT("Info overlay on");
	}
	else
	{
		ClearInfoOverlay();
		Status = TEXT("Info overlay off");
	}
	RefreshTimerState();
}

FString UAstrosolDevToolsComponent::MovementStateText() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	if (!OwnerCharacter)
	{
		return TEXT("none");
	}
	if (bFlying)
	{
		return bNoclip ? TEXT("noclip") : TEXT("fly");
	}
	if (OwnerCharacter->IsSpawnHeld())
	{
		return TEXT("spawn hold");
	}
	if (OwnerCharacter->IsInDropPod())
	{
		return TEXT("drop pod");
	}
	if (OwnerCharacter->IsFallDamageLocked())
	{
		return TEXT("fall");
	}
	const UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement();
	if (!Movement)
	{
		return TEXT("none");
	}
	if (Movement->IsFalling())
	{
		return TEXT("air");
	}
	if (OwnerCharacter->IsSprinting())
	{
		return TEXT("sprint");
	}
	if (Movement->IsMovingOnGround())
	{
		return TEXT("walk");
	}
	return TEXT("other");
}

void UAstrosolDevToolsComponent::PushInfoOverlay()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolHudWidget* Hud = OwnerCharacter ? OwnerCharacter->GetHudWidget() : nullptr;
	if (!Hud)
	{
		return;
	}

	const FVector Pos = GetPositionMeters();
	const float SpeedMs = OwnerCharacter->GetVelocity().Size() / 100.0f;
	const UAstrosolSurvivalComponent* Survival = OwnerCharacter->GetSurvival();
	const FAstrosolShelterSample Sample = Survival ? Survival->GetShelterSample() : FAstrosolShelterSample();
	const UAstrosolMiningComponent* Mining = OwnerCharacter->GetMining();
	const FString Aim = Mining ? Mining->DescribeAim() : FString();
	const float Rads = Survival ? Survival->GetRadsPerSecond() : 0.0f;

	FString Text = FString::Printf(
		TEXT("Pos %.1f %.1f %.1f m\nSpeed %.2f m/s\nMove %s\nDepth %.1f m\nShelter %.2f\nSun %.2f  Giant %.2f\nRads/s %.2f"),
		Pos.X, Pos.Y, Pos.Z,
		SpeedMs,
		*MovementStateText(),
		Sample.DepthM,
		Sample.Shelter,
		Sample.SunVisibility,
		Sample.GiantVisibility,
		Rads);
	if (!Aim.IsEmpty())
	{
		Text += TEXT("\n");
		Text += Aim;
	}
	Hud->SetDebugInfo(Text);
}

void UAstrosolDevToolsComponent::ClearInfoOverlay()
{
	AAstrosolCharacter* OwnerCharacter = Character();
	if (UAstrosolHudWidget* Hud = OwnerCharacter ? OwnerCharacter->GetHudWidget() : nullptr)
	{
		Hud->SetDebugInfo(FString());
	}
}

void UAstrosolDevToolsComponent::SetHudHidden(bool bOn)
{
	bHudHidden = bOn;
	AAstrosolCharacter* OwnerCharacter = Character();
	if (UAstrosolHudWidget* Hud = OwnerCharacter ? OwnerCharacter->GetHudWidget() : nullptr)
	{
		Hud->SetHudHidden(bOn);
	}
	Status = bOn ? TEXT("HUD hidden") : TEXT("HUD shown");
}

bool UAstrosolDevToolsComponent::IsHelmetHidden() const
{
	const AAstrosolCharacter* OwnerCharacter = Character();
	const UAstrosolSuitComponent* Suit = OwnerCharacter ? OwnerCharacter->GetSuit() : nullptr;
	return Suit && Suit->IsHelmetHidden();
}

void UAstrosolDevToolsComponent::SetHelmetHidden(bool bOn)
{
	AAstrosolCharacter* OwnerCharacter = Character();
	UAstrosolSuitComponent* Suit = OwnerCharacter ? OwnerCharacter->GetSuit() : nullptr;
	if (!Suit)
	{
		Status = TEXT("Helmet hide refused: suit missing");
		AstrosolLogFailure(TEXT("AstrosolDevTools helmet"), TEXT("UAstrosolDevToolsComponent::SetHelmetHidden"), TEXT("Suit component is missing"));
		return;
	}
	Suit->SetHelmetHidden(bOn);
	Status = bOn ? TEXT("Helmet hidden") : TEXT("Helmet shown");
}

float UAstrosolDevToolsComponent::GetGameSpeed() const
{
	return UGameplayStatics::GetGlobalTimeDilation(this);
}

void UAstrosolDevToolsComponent::SetGameSpeed(float Multiplier)
{
	const float MinSpeed = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("debug_game_speed_min"), 0.1f), 0.01f);
	const float MaxSpeed = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("debug_game_speed_max"), 8.0f), MinSpeed);
	const float Speed = FMath::Clamp(
		AstrosolDevToolsPrivate::FiniteOr(Multiplier, 1.0f, TEXT("AstrosolDevTools game speed"), TEXT("UAstrosolDevToolsComponent::SetGameSpeed")),
		MinSpeed,
		MaxSpeed);
	UGameplayStatics::SetGlobalTimeDilation(this, Speed);
	Status = FString::Printf(TEXT("Game speed %.2f"), Speed);
}

void UAstrosolDevToolsComponent::ClearFootprints()
{
	if (UAstrosolFootprintSubsystem* Prints = UAstrosolFootprintSubsystem::Get(this))
	{
		Prints->ClearAll();
		Status = TEXT("Footprints cleared");
		return;
	}
	Status = TEXT("Clear footprints refused: subsystem missing");
	AstrosolLogFailure(
		TEXT("AstrosolDevTools footprints"),
		TEXT("UAstrosolDevToolsComponent::ClearFootprints"),
		TEXT("Footprint subsystem is missing"));
}
