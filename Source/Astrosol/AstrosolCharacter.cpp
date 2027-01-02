#include "AstrosolCharacter.h"
#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolCheatWidget.h"
#include "AstrosolControls.h"
#include "AstrosolPauseWidget.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"
#include "AstrosolWorldLayout.h"
#include "AstrosolDevFlags.h"
#include "AstrosolDevTools.h"
#include "AstrosolDropPod.h"
#include "AstrosolFlashlightComponent.h"
#include "AstrosolHudWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolInventoryWidget.h"
#include "AstrosolJumpJetComponent.h"
#include "AstrosolItemContainer.h"
#include "AstrosolItemTypes.h"
#include "AstrosolBuildCube.h"
#include "AstrosolMachine.h"
#include "AstrosolMainMenuWidget.h"
#include "AstrosolSave.h"
#include "AstrosolMiningComponent.h"
#include "AstrosolPickup.h"
#include "AstrosolMoonInvoker.h"
#include "AstrosolRockField.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSuitComponent.h"
#include "AstrosolSurvivalComponent.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "CollisionShape.h"
#include "VoxelRender/IVoxelLODManager.h"
#include "VoxelRender/IVoxelRenderer.h"
#include "VoxelRender/VoxelProceduralMeshComponent.h"
#include "VoxelData/VoxelData.h"
#include "VoxelGenerators/VoxelGeneratorInstance.h"
#include "VoxelTools/VoxelDataTools.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"

namespace AstrosolCharacterGravity
{
	constexpr float DefaultGravityMs2 = 5.0f;
	constexpr float DefaultJumpHeightM = 2.1f;
	constexpr float MinGravityMs2 = 0.5f;

	float ReadGravityMs2()
	{
		const float Gravity = AstrosolGameConfig::GetFloat(TEXT("gravity"), DefaultGravityMs2);
		if (!FMath::IsFinite(Gravity) || Gravity <= 0.0f)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter gravity"),
				TEXT("AstrosolCharacterGravity::ReadGravityMs2"),
				FString::Printf(TEXT("gravity %.3f is not a usable downward acceleration; using %.3f"), Gravity, DefaultGravityMs2));
			return DefaultGravityMs2;
		}
		if (Gravity < MinGravityMs2)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter gravity"),
				TEXT("AstrosolCharacterGravity::ReadGravityMs2"),
				FString::Printf(TEXT("gravity %.3f is below %.3f; using %.3f"), Gravity, MinGravityMs2, MinGravityMs2));
			return MinGravityMs2;
		}
		return Gravity;
	}

	float ReadJumpHeightM()
	{
		const float Height = AstrosolGameConfig::GetFloat(TEXT("jump_height"), DefaultJumpHeightM);
		if (!FMath::IsFinite(Height) || Height <= 0.0f)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter jump height"),
				TEXT("AstrosolCharacterGravity::ReadJumpHeightM"),
				FString::Printf(TEXT("jump_height %.3f is not a usable height; using %.3f"), Height, DefaultJumpHeightM));
			return DefaultJumpHeightM;
		}
		return Height;
	}

	float JumpZVelocityCms(float GravityMs2, float JumpHeightM)
	{
		return FMath::Sqrt(2.0f * GravityMs2 * JumpHeightM) * 100.0f;
	}
}

namespace AstrosolCaveStream
{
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

	const IAstrosolCaveOpenings* CaveOpenings(AVoxelWorld* VoxelWorld)
	{
		const FAstrosolMoonGeneratorInstance* Generator = MoonGenerator(VoxelWorld);
		if (!Generator)
		{
			return nullptr;
		}
		const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = Generator->GetWorldLayout();
		return Layout.IsValid() ? Layout->GetCaveOpenings() : nullptr;
	}

	/** Reads generated and dug terrain alike, also where collision is not loaded. */
	bool IsSolid(AVoxelWorld* VoxelWorld, const FVector& Point)
	{
		float Density = 1.0f;
		UVoxelDataTools::GetValue(Density, VoxelWorld, VoxelWorld->GlobalToLocal(Point));
		return Density <= 0.0f;
	}
}

namespace AstrosolSpawnHold
{
	// PROTECTED FIX: spawn sweep reaches crater floors. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// A short sweep can miss the ground when spawn sits above a crater, which leaves the
	// player frozen in the air.
	// Spawn can sit more than 12 m above a crater floor. Keep the capsule
	// sweep long enough to reach that ground even if the collision box is short.
	constexpr float SpawnDropReachCm = 3200.0f;

	struct FSweepSetup
	{
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		FCollisionShape CapsuleShape;
		FQuat SweepRot = FQuat::Identity;
	};

	FSweepSetup MakeSweep(const AAstrosolCharacter& Character, const UAstrosolMoonInvokerComponent* VoxelInvoker)
	{
		const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
		const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 96.0f;
		float TraceDownCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_collision_range_m"), 40.0f), 8.0f) * 100.0f;
		if (VoxelInvoker)
		{
			TraceDownCm = FMath::Max(TraceDownCm, VoxelInvoker->GetSpawnTraceDownCm());
		}
		TraceDownCm = FMath::Max(TraceDownCm, SpawnDropReachCm);

		FSweepSetup Sweep;
		Sweep.Start = Character.GetActorLocation();
		Sweep.End = Sweep.Start - FVector(0.0f, 0.0f, HalfHeight + TraceDownCm);
		Sweep.CapsuleShape = Capsule
			? Capsule->GetCollisionShape()
			: FCollisionShape::MakeCapsule(42.0f, HalfHeight);
		Sweep.SweepRot = Capsule ? Capsule->GetComponentQuat() : FQuat::Identity;
		return Sweep;
	}

	void AppendSweepHits(
		UWorld* World,
		const FSweepSetup& Sweep,
		ECollisionChannel Channel,
		FCollisionQueryParams& Params,
		TArray<FHitResult>& OutHits)
	{
		TArray<FHitResult> ChannelHits;
		World->SweepMultiByChannel(
			ChannelHits,
			Sweep.Start,
			Sweep.End,
			Sweep.SweepRot,
			Channel,
			Sweep.CapsuleShape,
			Params);
		OutHits.Append(ChannelHits);
	}

	// PROTECTED FIX: only voxel terrain releases spawn hold. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Accept only a hit on voxel terrain collision. Other hits are skipped so the player is
	// not dropped into empty space.
	bool FindVoxelGround(
		UWorld* World,
		const AActor* IgnoreActor,
		const FSweepSetup& Sweep,
		FHitResult& OutHit,
		FString* OutMissReason)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolSpawnHold), false, IgnoreActor);
		Params.bFindInitialOverlaps = true;

		FString LastOtherHit;

		for (int32 Attempt = 0; Attempt < 8; ++Attempt)
		{
			TArray<FHitResult> Hits;
			AppendSweepHits(World, Sweep, ECC_Pawn, Params, Hits);
			AppendSweepHits(World, Sweep, ECC_WorldStatic, Params, Hits);
			AppendSweepHits(World, Sweep, ECC_Visibility, Params, Hits);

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
					const AActor* HitActor = Hit.GetActor();
					LastOtherHit = HitActor ? HitActor->GetName() : Other->GetName();
				}
			}

			if (!bIgnoredOther)
			{
				break;
			}
		}

		if (OutMissReason)
		{
			if (!LastOtherHit.IsEmpty())
			{
				*OutMissReason = FString::Printf(TEXT("hit a non-voxel object (%s)"), *LastOtherHit);
			}
			else
			{
				*OutMissReason = TEXT("no hit");
			}
		}
		return false;
	}
}

AAstrosolCharacter::AAstrosolCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, 64.0f));
	FirstPersonCamera->bUsePawnControlRotation = true;

	VoxelInvoker = CreateDefaultSubobject<UAstrosolMoonInvokerComponent>(TEXT("VoxelInvoker"));
	VoxelInvoker->SetupAttachment(GetCapsuleComponent());
	if (VoxelInvoker)
	{
		VoxelInvoker->bUseForLOD = true;
		VoxelInvoker->bUseForCollisions = true;
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter voxel invoker"),
			TEXT("AAstrosolCharacter::AAstrosolCharacter"),
			TEXT("Failed to create the moon box invoker component"));
	}

	NearVoxelInvoker = CreateDefaultSubobject<UAstrosolMoonInvokerComponent>(TEXT("NearVoxelInvoker"));
	NearVoxelInvoker->SetupAttachment(GetCapsuleComponent());
	if (NearVoxelInvoker)
	{
		NearVoxelInvoker->bUseForLOD = true;
		NearVoxelInvoker->bUseForCollisions = false;
		NearVoxelInvoker->bNearDeepLoad = true;
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter near voxel invoker"),
			TEXT("AAstrosolCharacter::AAstrosolCharacter"),
			TEXT("Failed to create the near deep-load invoker component"));
	}

	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetHiddenInGame(true);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->JumpZVelocity = AstrosolCharacterGravity::JumpZVelocityCms(
		AstrosolCharacterGravity::DefaultGravityMs2,
		AstrosolCharacterGravity::DefaultJumpHeightM);
	// The jump jet grants air control while it is on.
	GetCharacterMovement()->AirControl = 0.0f;

	Survival = CreateDefaultSubobject<UAstrosolSurvivalComponent>(TEXT("Survival"));
	Inventory = CreateDefaultSubobject<UAstrosolInventoryComponent>(TEXT("Inventory"));
	Mining = CreateDefaultSubobject<UAstrosolMiningComponent>(TEXT("Mining"));
	Flashlight = CreateDefaultSubobject<UAstrosolFlashlightComponent>(TEXT("Flashlight"));
	Suit = CreateDefaultSubobject<UAstrosolSuitComponent>(TEXT("Suit"));
	JumpJet = CreateDefaultSubobject<UAstrosolJumpJetComponent>(TEXT("JumpJet"));
	DevTools = CreateDefaultSubobject<UAstrosolDevToolsComponent>(TEXT("DevTools"));
	if (!Survival || !Inventory || !Mining || !Flashlight || !Suit || !JumpJet || !DevTools)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter suit components"),
			TEXT("AAstrosolCharacter::AAstrosolCharacter"),
			TEXT("Failed to create survival, inventory, mining, flashlight, suit, jump jet, or dev tools"));
	}
}

void AAstrosolCharacter::BeginPlay()
{
	Super::BeginPlay();
	AstrosolDevFlags::Reset();
	bIgnoreSpawnLand = true;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		const float GravityMs2 = AstrosolCharacterGravity::ReadGravityMs2();
		const float JumpHeightM = AstrosolCharacterGravity::ReadJumpHeightM();
		SavedGravityScale = 1.0f;
		Movement->GravityScale = SavedGravityScale;
		Movement->JumpZVelocity = AstrosolCharacterGravity::JumpZVelocityCms(GravityMs2, JumpHeightM);
		if (UWorld* World = GetWorld())
		{
			const float WorldGravityMs2 = -World->GetGravityZ() / 100.0f;
			if (!FMath::IsNearlyEqual(WorldGravityMs2, GravityMs2, 0.05f))
			{
				AstrosolLogFailure(
					TEXT("AstrosolCharacter world gravity"),
					TEXT("AAstrosolCharacter::BeginPlay"),
					FString::Printf(
						TEXT("World gravity is %.3f m/s² but Config/player.cfg gravity is %.3f m/s²"),
						WorldGravityMs2,
						GravityMs2));
			}
		}
		ApplyWalkSlope();
		SprintSpeedMultiplier = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("sprint_speed_multiplier"), 1.5f), 1.0f);
		SprintMaxAngleDeg = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("sprint_max_angle"), 50.0f), 0.0f, 180.0f);
		SprintKey = AstrosolGameConfig::GetBind(TEXT("sprint"), EKeys::LeftShift);
		LedgeDropSpeedShare = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("ledge_drop_speed_share"), 0.25f), 0.0f);
		LedgeMinDropCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("ledge_min_drop"), 1.0f), 0.0f) * 100.0f;
	}
	if (VoxelInvoker)
	{
		VoxelInvoker->ApplyConfig();
		VoxelInvoker->bSpawnHold = true;
	}
	if (NearVoxelInvoker)
	{
		NearVoxelInvoker->ApplyConfig();
		NearVoxelInvoker->bSpawnHold = true;
		NearVoxelInvoker->bNearDeepLoad = true;
		NearVoxelInvoker->bUseForCollisions = false;
	}
	BeginSpawnHold();
	bLastSpawnHold = true;
	bLastUnderground = false;
	if (UWorld* World = GetWorld())
	{
		SpawnHoldStartSeconds = World->GetTimeSeconds();
	}
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (PlayerController->PlayerCameraManager)
		{
			PlayerController->PlayerCameraManager->ViewPitchMin = -85.0f;
			PlayerController->PlayerCameraManager->ViewPitchMax = 85.0f;
		}
	}
	LogSpawnViewIfUnexpected();
	if (DevTools)
	{
		DevTools->DisableEngineWireframeBind();
	}
	EnsureHud();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(UiTimer, this, &AAstrosolCharacter::RefreshOpenUi, 0.25f, true);
		const float StreamSeconds = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_timer_s"), 0.25f), 0.05f);
		World->GetTimerManager().SetTimer(StreamTimer, this, &AAstrosolCharacter::TickWorldStream, StreamSeconds, true);
	}
	if (AstrosolControls::UiCaptureWanted())
	{
		PrepareDropPod();
	}
	else
	{
		ShowMainMenu();
	}
	StartUiCapture();
}

void AAstrosolCharacter::PrepareDropPod()
{
	if (!AAstrosolDropPod::IsEnabled() || !FindVoxelWorld() || AstrosolControls::UiCaptureWanted())
	{
		return;
	}
	bDropPodPending = true;
	bDropPodControlsLocked = true;
	if (Survival)
	{
		Survival->SetPodLifeSupport(true, AAstrosolDropPod::CabinTempC());
	}
	// Keep the view dark while the ground loads, so play opens inside the pod.
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->SetManualCameraFade(1.0f, FLinearColor::Black, false);
	}
}

void AAstrosolCharacter::ShowMainMenu()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		AstrosolLogFailure(TEXT("AstrosolCharacter main menu"), TEXT("AAstrosolCharacter::ShowMainMenu"), TEXT("The player controller is missing"));
		PrepareDropPod();
		return;
	}
	if (!MainMenuWidget)
	{
		MainMenuWidget = CreateWidget<UAstrosolMainMenuWidget>(PlayerController, UAstrosolMainMenuWidget::StaticClass());
		if (!MainMenuWidget)
		{
			AstrosolLogFailure(TEXT("AstrosolCharacter main menu"), TEXT("AAstrosolCharacter::ShowMainMenu"), TEXT("Failed to create the main menu"));
			PrepareDropPod();
			return;
		}
		MainMenuWidget->SetOwnerCharacter(this);
		MainMenuWidget->Build();
	}
	bMainMenuOpen = true;
	bDropPodControlsLocked = true;
	MainMenuWidget->AddToViewport(300);
	ApplyCursorMode();
}

void AAstrosolCharacter::HideMainMenu()
{
	bMainMenuOpen = false;
	if (MainMenuWidget)
	{
		MainMenuWidget->RemoveFromParent();
	}
	ApplyCursorMode();
}

void AAstrosolCharacter::StartNewGame()
{
	if (!bMainMenuOpen)
	{
		return;
	}
	HideMainMenu();
	bDropPodControlsLocked = false;
	PrepareDropPod();
	if (!bSpawnHeld)
	{
		StartDropPod();
	}
	if (UAstrosolSaveSubsystem* Save = UAstrosolSaveSubsystem::Get(this))
	{
		Save->StartAutosave();
	}
}

void AAstrosolCharacter::LoadSavedGame()
{
	if (!bMainMenuOpen)
	{
		return;
	}
	if (!UAstrosolSaveSubsystem::HasSaveFile())
	{
		AstrosolLogFailure(TEXT("AstrosolCharacter load"), TEXT("AAstrosolCharacter::LoadSavedGame"), TEXT("There is no autosave to load"));
		return;
	}
	HideMainMenu();
	bLoadPending = true;
	bDropPodControlsLocked = false;
	if (!bSpawnHeld)
	{
		BeginLoadedRun();
	}
}

void AAstrosolCharacter::BeginLoadedRun()
{
	bLoadPending = false;
	bLoadedRun = true;
	PrepareDropPod();
	if (!bSpawnHeld)
	{
		StartDropPod();
	}
	FinishLoadedRun();
}

void AAstrosolCharacter::FinishLoadedRun()
{
	if (!bLoadedRun)
	{
		return;
	}
	UAstrosolSaveSubsystem* Save = UAstrosolSaveSubsystem::Get(this);
	if (!Save || !Save->LoadNow())
	{
		AstrosolLogFailure(TEXT("AstrosolCharacter load"), TEXT("AAstrosolCharacter::FinishLoadedRun"), TEXT("The autosave could not be loaded, so this run stays a new game"));
	}
	bLoadedRun = false;
	if (Save)
	{
		Save->StartAutosave();
	}
}

void AAstrosolCharacter::RestoreLoadedOnFoot()
{
	UnlockDropPodControls();
	SetActorEnableCollision(false);
	if (Survival)
	{
		Survival->SetPodLifeSupport(false);
	}
	if (Suit)
	{
		Suit->SetRidingDropPod(false);
	}
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (PlayerController->PlayerCameraManager)
		{
			PlayerController->PlayerCameraManager->StopCameraFade();
		}
	}
	bLoadGroundHold = true;
	bSpawnHeld = true;
	if (UWorld* World = GetWorld())
	{
		SpawnHoldStartSeconds = World->GetTimeSeconds();
	}
	BeginSpawnHold();
}

void AAstrosolCharacter::StartDropPod()
{
	if (bMainMenuOpen || !bDropPodPending)
	{
		return;
	}
	bDropPodPending = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	AAstrosolDropPod* Pod = Movement ? AAstrosolDropPod::SpawnForLanding(FindVoxelWorld()) : nullptr;
	if (!Pod)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter drop pod"),
			TEXT("AAstrosolCharacter::StartDropPod"),
			TEXT("The drop pod could not be placed, so play starts on foot"));
		APlayerController* PlayerController = Cast<APlayerController>(GetController());
		if (PlayerController && PlayerController->PlayerCameraManager)
		{
			PlayerController->PlayerCameraManager->StopCameraFade();
		}
		if (Survival)
		{
			Survival->SetPodLifeSupport(false);
		}
		UnlockDropPodControls();
		return;
	}

	DropPod = Pod;
	if (Inventory && FAstrosolInventorySettings::Load().bSuppliesInLocker)
	{
		Inventory->StowStartingSupplies(Pod->GetLocker());
	}
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	SetActorEnableCollision(false);
	Pod->BeginRide(this);
}

void AAstrosolCharacter::StartDropPodTumble(float SecondsToGround)
{
	if (Suit)
	{
		Suit->StartPodFall(SecondsToGround);
	}
}

void AAstrosolCharacter::LimitDropPodLook(float CenterYaw, float HalfArcDeg)
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !PlayerController->PlayerCameraManager)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter drop pod look"),
			TEXT("AAstrosolCharacter::LimitDropPodLook"),
			TEXT("The camera manager is missing, so look in the drop pod seat is not limited"));
		return;
	}
	PlayerController->PlayerCameraManager->ViewYawMin = CenterYaw - HalfArcDeg;
	PlayerController->PlayerCameraManager->ViewYawMax = CenterYaw + HalfArcDeg;
}

void AAstrosolCharacter::FreeDropPodLook()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		const APlayerCameraManager* Defaults = GetDefault<APlayerCameraManager>(PlayerController->PlayerCameraManager->GetClass());
		PlayerController->PlayerCameraManager->ViewYawMin = Defaults->ViewYawMin;
		PlayerController->PlayerCameraManager->ViewYawMax = Defaults->ViewYawMax;
	}
}

void AAstrosolCharacter::TumbleOutOfDropPod(const FVector& Location, const FRotator& Facing)
{
	FreeDropPodLook();
	if (bInventoryOpen)
	{
		CloseInventory();
	}
	SetActorLocationAndRotation(Location, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* PlayerController = GetController())
	{
		PlayerController->SetControlRotation(Facing);
	}
	SetActorEnableCollision(true);
	bIgnoreSpawnLand = false;
	bWasAirborne = false;
	MaxFallSpeedCms = 0.0f;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->GravityScale = SavedGravityScale;
		Movement->SetMovementMode(MOVE_Walking);
		Movement->StopMovementImmediately();
	}
	if (Survival)
	{
		Survival->SetPodLifeSupport(false);
	}
	if (Suit)
	{
		Suit->StartPodFall();
	}
}

void AAstrosolCharacter::UnlockDropPodControls()
{
	bDropPodControlsLocked = false;
	bDropPodLookLocked = false;
	FreeDropPodLook();
}

void AAstrosolCharacter::EjectPressed()
{
	if (bInventoryOpen || bCheatMenuOpen)
	{
		return;
	}
	if (AAstrosolDropPod* Pod = DropPod.Get())
	{
		Pod->TryEject();
	}
}

void AAstrosolCharacter::InteractPressed()
{
	if (bInventoryOpen || bCheatMenuOpen)
	{
		return;
	}
	AAstrosolDropPod* Pod = DropPod.Get();
	if (Pod && Pod->IsLookingAtLocker())
	{
		OpenContainer(Pod->GetLocker());
		return;
	}
	if (bDropPodControlsLocked)
	{
		return;
	}

	UCameraComponent* Camera = FirstPersonCamera;
	UWorld* World = GetWorld();
	if (!Camera || !World || !Inventory)
	{
		return;
	}
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * 600.0f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolPickup), true, this);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)
		&& !World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		return;
	}

	if (AAstrosolPickup* Pickup = Cast<AAstrosolPickup>(Hit.GetActor()))
	{
		if (Pickup->GetItemId() == EAstrosolItemId::None || !Inventory->CanAddItem(Pickup->GetItemId(), 1))
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter pickup"),
				TEXT("AAstrosolCharacter::InteractPressed"),
				TEXT("Backpack has no room for the pickup"));
			return;
		}
		Inventory->AddItem(Pickup->GetItemId(), 1);
		Pickup->Destroy();
		return;
	}

	if (AAstrosolBuildCube* Cube = Cast<AAstrosolBuildCube>(Hit.GetActor()))
	{
		if (Cube->IsDoor())
		{
			Cube->ToggleDoor(GetActorLocation());
		}
		return;
	}

	if (AAstrosolMachine* Machine = Cast<AAstrosolMachine>(Hit.GetActor()))
	{
		OpenMachine(Machine);
		return;
	}

	if (UAstrosolRockField* Rocks = UAstrosolRockField::Get(this))
	{
		FAstrosolRockInfo Rock;
		if (Rocks->FindRock(Hit, Rock) && Rock.bSmall)
		{
			if (Rock.DropId == EAstrosolItemId::None || !Inventory->CanAddItem(Rock.DropId, 1))
			{
				AstrosolLogFailure(
					TEXT("AstrosolCharacter rock pickup"),
					TEXT("AAstrosolCharacter::InteractPressed"),
					TEXT("Backpack has no room for the small rock"));
				return;
			}
			if (Rocks->BreakRock(Rock.Id))
			{
				Inventory->AddItem(Rock.DropId, 1);
			}
		}
	}
}

void AAstrosolCharacter::EjectOrInteractPressed()
{
	InteractPressed();
	EjectPressed();
}

void AAstrosolCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bFlying = DevTools && DevTools->IsFlying();
	if (!bFlying)
	{
		TrackFallSpeed();
		CheckLedgeLaunch(DeltaSeconds);
	}
	ClampLookPitch();
	ApplyUphillWalkSpeed();
	TickLadder();
	UpdatePickupPrompt();
}

void AAstrosolCharacter::UpdatePickupPrompt()
{
	UAstrosolHudWidget* Hud = HudWidget;
	if (bDropPodControlsLocked)
	{
		return;
	}
	if (bInventoryOpen || bCheatMenuOpen || bPauseOpen)
	{
		if (bPickupPromptShown && Hud)
		{
			Hud->SetInteractPrompt(FString());
			bPickupPromptShown = false;
		}
		return;
	}
	UCameraComponent* Camera = FirstPersonCamera;
	UWorld* World = GetWorld();
	if (!Hud || !Camera || !World)
	{
		return;
	}

	bool bShow = false;
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * 600.0f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolPickupPrompt), true, this);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)
		|| World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		if (Cast<AAstrosolPickup>(Hit.GetActor()))
		{
			bShow = true;
		}
		else if (Cast<AAstrosolMachine>(Hit.GetActor()))
		{
			bShow = true;
		}
		else if (AAstrosolBuildCube* Cube = Cast<AAstrosolBuildCube>(Hit.GetActor()))
		{
			bShow = Cube->IsDoor();
		}
		else if (UAstrosolRockField* Rocks = UAstrosolRockField::Get(this))
		{
			FAstrosolRockInfo Rock;
			bShow = Rocks->FindRock(Hit, Rock) && Rock.bSmall;
		}
	}
	if (bShow)
	{
		Hud->SetInteractPrompt(TEXT("E"));
		bPickupPromptShown = true;
	}
	else if (bPickupPromptShown)
	{
		Hud->SetInteractPrompt(FString());
		bPickupPromptShown = false;
	}
}

bool AAstrosolCharacter::IsFallDamageLocked() const
{
	return Suit && Suit->IsFallDamagePlaying();
}

bool AAstrosolCharacter::SprintControlsAvailable() const
{
	// Wrist cursor does not take movement away, so sprint stays allowed while it is up.
	return !bSpawnHeld && !bDropPodControlsLocked && !bInventoryOpen && !bCheatMenuOpen && !IsFallDamageLocked();
}

bool AAstrosolCharacter::SprintKeyDown() const
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return false;
	}
	const FKey Key = SprintKey.IsValid() ? SprintKey : EKeys::LeftShift;
	return PlayerController->IsInputKeyDown(Key) && !AstrosolControls::IsTaken(Key);
}

void AAstrosolCharacter::RefreshSprintHeld()
{
	bSprintHeld = SprintKeyDown();
}

bool AAstrosolCharacter::HasForwardSprintInput() const
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	FVector Dir = FVector::ZeroVector;
	if (Movement)
	{
		Dir = Movement->GetCurrentAcceleration();
		Dir.Z = 0.0;
	}
	if (Dir.IsNearlyZero())
	{
		Dir = GetPendingMovementInputVector();
		Dir.Z = 0.0;
	}
	if (Dir.IsNearlyZero())
	{
		Dir = GetVelocity();
		Dir.Z = 0.0;
	}
	if (Dir.IsNearlyZero())
	{
		return false;
	}

	FVector Facing = GetActorForwardVector();
	Facing.Z = 0.0;
	if (Facing.IsNearlyZero())
	{
		return false;
	}

	Dir.Normalize();
	Facing.Normalize();
	const float Limit = FMath::Cos(FMath::DegreesToRadians(SprintMaxAngleDeg));
	return FVector::DotProduct(Dir, Facing) >= Limit;
}

bool AAstrosolCharacter::WantsSprintSpeed() const
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	return SprintKeyDown() && SprintControlsAvailable() && Movement && Movement->IsMovingOnGround() && HasForwardSprintInput();
}

bool AAstrosolCharacter::IsSprinting() const
{
	if (!WantsSprintSpeed())
	{
		return false;
	}
	const FVector HorizontalVelocity(GetVelocity().X, GetVelocity().Y, 0.0f);
	return HorizontalVelocity.SizeSquared() > 100.0f;
}

void AAstrosolCharacter::SprintPressed()
{
	RefreshSprintHeld();
	ApplyUphillWalkSpeed();
}

void AAstrosolCharacter::SprintReleased()
{
	bSprintHeld = false;
	ApplyUphillWalkSpeed();
}

void AAstrosolCharacter::ClampLookPitch()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return;
	}

	FRotator Control = PlayerController->GetControlRotation();
	const float Clamped = FMath::ClampAngle(Control.Pitch, -85.0f, 85.0f);
	if (!FMath::IsNearlyEqual(Control.Pitch, Clamped))
	{
		Control.Pitch = Clamped;
		Control.Roll = 0.0f;
		PlayerController->SetControlRotation(Control);
	}
}

void AAstrosolCharacter::ApplyWalkSlope()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter walk slope"),
			TEXT("AAstrosolCharacter::ApplyWalkSlope"),
			TEXT("Character movement is missing, so the walkable slope cannot be set"));
		return;
	}

	WalkableFloorAngleDeg = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("walkable_floor_angle"), 60.0f), 1.0f, 89.0f);
	UphillSlowFraction = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("uphill_slow_percent"), 50.0f), 0.0f, 90.0f) / 100.0f;
	Movement->SetWalkableFloorAngle(WalkableFloorAngleDeg);
	BaseWalkSpeedCms = Movement->MaxWalkSpeed;
}

void AAstrosolCharacter::ApplyUphillWalkSpeed()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}
	if (BaseWalkSpeedCms <= 0.0f)
	{
		BaseWalkSpeedCms = Movement->MaxWalkSpeed;
	}

	RefreshSprintHeld();
	float WalkBaseCms = BaseWalkSpeedCms;
	if (WantsSprintSpeed())
	{
		WalkBaseCms *= SprintSpeedMultiplier;
	}

	float Speed = WalkBaseCms;
	if (Movement->IsMovingOnGround() && Movement->CurrentFloor.bBlockingHit)
	{
		const FVector Normal = Movement->CurrentFloor.HitResult.ImpactNormal.GetSafeNormal();
		const float SlopeDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Normal.Z, -1.0f, 1.0f)));
		const FVector HorizontalVelocity(GetVelocity().X, GetVelocity().Y, 0.0f);
		// PROTECTED FIX: uphill slowdown direction. Keep this fix; see "Protected fixes" in GAME_RULES.md.
		// The sign here was once flipped, so walking downhill was slow and walking uphill was full
		// speed. Do not negate Normal.X or Normal.Y. Moving against Downhill (negative dot
		// product) is uphill and is the only case that slows.
		// Floor normal XY points downhill.
		const FVector Downhill(Normal.X, Normal.Y, 0.0f);
		if (SlopeDeg > 1.0f
			&& HorizontalVelocity.SizeSquared() > 1.0f
			&& FVector::DotProduct(HorizontalVelocity, Downhill) < 0.0f)
		{
			const float Climb = FMath::Clamp(SlopeDeg / FMath::Max(WalkableFloorAngleDeg, 1.0f), 0.0f, 1.0f);
			Speed = WalkBaseCms * (1.0f - UphillSlowFraction * Climb);
		}
	}
	Movement->MaxWalkSpeed = Speed;
}

void AAstrosolCharacter::TickLadder()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	UWorld* World = GetWorld();
	if (!Movement || !Capsule || !World || bSpawnHeld || bDropPodControlsLocked || bInventoryOpen)
	{
		return;
	}

	AAstrosolBuildCube* Ladder = nullptr;
	const FVector Loc = GetActorLocation();
	for (TActorIterator<AAstrosolBuildCube> It(World); It; ++It)
	{
		if (!It->IsLadder())
		{
			continue;
		}
		const FVector LadderLoc = It->GetActorLocation();
		if (FVector::Dist2D(Loc, LadderLoc) < 70.0f && Loc.Z > LadderLoc.Z - 40.0f && Loc.Z < LadderLoc.Z + 220.0f)
		{
			Ladder = *It;
			break;
		}
	}

	if (!Ladder)
	{
		if (Movement->MovementMode == MOVE_Flying && !DevTools)
		{
			Movement->SetMovementMode(MOVE_Falling);
		}
		else if (Movement->MovementMode == MOVE_Flying && DevTools && !DevTools->IsFlying())
		{
			Movement->SetMovementMode(MOVE_Falling);
		}
		return;
	}

	const FVector ToLadder = (Ladder->GetActorLocation() - Loc).GetSafeNormal2D();
	const FVector Input = GetLastMovementInputVector();
	const float Toward = FVector::DotProduct(Input.GetSafeNormal2D(), ToLadder);
	const bool bWalkIn = Toward > 0.2f
		|| FMath::Abs(Input.Z) > 0.1f
		|| Movement->MovementMode == MOVE_Flying;
	if (!bWalkIn)
	{
		return;
	}

	Movement->SetMovementMode(MOVE_Flying);
	const float LookPitch = FirstPersonCamera ? FirstPersonCamera->GetComponentRotation().Pitch : GetControlRotation().Pitch;
	float Climb = 0.0f;
	if (LookPitch > 20.0f)
	{
		Climb = 180.0f;
	}
	else if (LookPitch < -20.0f)
	{
		Climb = -180.0f;
	}
	else if (Toward > 0.2f)
	{
		Climb = 180.0f;
	}
	else if (Toward < -0.2f)
	{
		Climb = -180.0f;
	}
	FVector Vel = Movement->Velocity;
	Vel.X *= 0.2f;
	Vel.Y *= 0.2f;
	Vel.Z = Climb;
	Movement->Velocity = Vel;
}

namespace AstrosolLedge
{
	constexpr float NearCm = 60.0f;
	constexpr float FarCm = 120.0f;
	constexpr float MaxProbeCm = 800.0f;
	constexpr float ProbeRadiusCm = 20.0f;
	constexpr float MinSpeedCms = 50.0f;
	constexpr float CarryEaseSeconds = 0.15f;
	constexpr float GrazeSeconds = 0.12f;
}

void AAstrosolCharacter::CheckLedgeLaunch(float DeltaSeconds)
{
	using namespace AstrosolLedge;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	UWorld* World = GetWorld();
	if (!Movement || !Capsule || !World || DeltaSeconds <= 0.0f || LedgeDropSpeedShare <= 0.0f)
	{
		return;
	}
	if (LedgeAirSeconds >= 0.0f)
	{
		LedgeAirSeconds += DeltaSeconds;
	}
	if (!Movement->IsMovingOnGround() || bSpawnHeld || bDropPodControlsLocked || IsFallDamageLocked()
		|| (DevTools && DevTools->ShouldSkipLedgeLaunch()))
	{
		bLedgeHasLastZ = false;
		LedgeCarriedZ = 0.0f;
		return;
	}

	const FVector Here = Capsule->GetComponentLocation();
	if (bLedgeHasLastZ)
	{
		const float NowZ = static_cast<float>((Here.Z - LedgeLastZ) / DeltaSeconds);
		LedgeCarriedZ = FMath::Lerp(LedgeCarriedZ, FMath::Clamp(NowZ, -1500.0f, 1500.0f), 1.0f - FMath::Exp(-DeltaSeconds / CarryEaseSeconds));
	}
	LedgeLastZ = Here.Z;
	bLedgeHasLastZ = true;

	const FVector Flat(Movement->Velocity.X, Movement->Velocity.Y, 0.0);
	const float Speed = static_cast<float>(Flat.Size());
	if (Speed < MinSpeedCms)
	{
		return;
	}
	const FVector Dir = Flat / Speed;
	const float Limit = LedgeDropSpeedShare * (BaseWalkSpeedCms > 0.0f ? BaseWalkSpeedCms : Movement->MaxWalkSpeed);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolLedge), false, this);
	FCollisionResponseParams Response;
	Capsule->InitSweepCollisionParams(Params, Response);
	const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
	const FCollisionShape Probe = FCollisionShape::MakeSphere(ProbeRadiusCm);
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Reach = HalfHeight + FMath::Max(LedgeMinDropCm, 100.0f) + 100.0f;

	// Height of the ground a given distance ahead. Returns false when a wall is in the way.
	auto GroundAt = [&](float Ahead, float& OutZ) -> bool
	{
		const FVector Start = Here + Dir * Ahead;
		FHitResult Hit;
		if (Ahead > 0.0f && World->LineTraceSingleByChannel(Hit, Here, Start, Channel, Params, Response))
		{
			return false;
		}
		if (World->SweepSingleByChannel(Hit, Start, Start - FVector(0.0, 0.0, Reach), FQuat::Identity, Channel, Probe, Params, Response))
		{
			if (Hit.bStartPenetrating)
			{
				return false;
			}
			OutZ = static_cast<float>(Hit.Location.Z - Here.Z);
			return true;
		}
		OutZ = -Reach;
		return true;
	};

	float BaseZ = 0.0f;
	float NearZ = 0.0f;
	float FarZ = 0.0f;
	const bool bClear = GroundAt(0.0f, BaseZ) && GroundAt(NearCm, NearZ) && GroundAt(FarCm, FarZ);
	const float NearDrop = bClear ? Speed * (BaseZ - NearZ) / NearCm : 0.0f;
	const float FarDrop = bClear ? Speed * (BaseZ - FarZ) / FarCm : 0.0f;

	if (!bLedgeArmed)
	{
		// After a landing, wait for gentler ground so one slope is not a chain of bounces.
		bLedgeArmed = FarDrop <= Limit;
		if (bLedgeArmed)
		{
			LedgeGrazes = 0;
		}
		return;
	}
	// The ground right underfoot must already be falling away, or the player would land again at once.
	if (NearDrop <= Limit || FarDrop <= Limit)
	{
		return;
	}

	if (BaseZ - FarZ < LedgeMinDropCm)
	{
		const float Gradient = FMath::Max((BaseZ - FarZ) / FarCm, 0.01f);
		const float Ahead = FMath::Clamp(LedgeMinDropCm / Gradient * 1.25f, FarCm, MaxProbeCm);
		float DeepZ = 0.0f;
		if (!GroundAt(Ahead, DeepZ) || BaseZ - DeepZ < LedgeMinDropCm)
		{
			return;
		}
	}

	// Carry the climb or descent from just before the edge, kept above the ground ahead.
	const float LaunchZ = FMath::Clamp(LedgeCarriedZ, -Limit, Limit);
	Movement->SetMovementMode(MOVE_Falling);
	Movement->Velocity = FVector(Flat.X, Flat.Y, LaunchZ);
	bLedgeArmed = false;
	bWasAirborne = true;
	MaxFallSpeedCms = FMath::Max(-LaunchZ, 0.0f);
	LedgeAirSeconds = 0.0f;
}

void AAstrosolCharacter::TrackFallSpeed()
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}

	if (Move->IsFalling())
	{
		bWasAirborne = true;
		// Keep the latest downward speed. Landed may run after velocity is already gone.
		MaxFallSpeedCms = FMath::Max(-GetVelocity().Z, 0.0f);
	}
}

void AAstrosolCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (DevTools)
	{
		DevTools->DisableEngineWireframeBind();
	}
	if (bSpawnHeld)
	{
		BeginSpawnHold();
		APlayerController* PlayerController = Cast<APlayerController>(NewController);
		if (bDropPodPending && PlayerController && PlayerController->PlayerCameraManager)
		{
			PlayerController->PlayerCameraManager->SetManualCameraFade(1.0f, FLinearColor::Black, false);
		}
	}
}

void AAstrosolCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (InventoryWidget)
	{
		InventoryWidget->ReleaseListener();
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UiTimer);
		World->GetTimerManager().ClearTimer(StreamTimer);
	}
	for (const TWeakObjectPtr<AActor>& Actor : LookAheadActors)
	{
		if (Actor.IsValid())
		{
			Actor->Destroy();
		}
	}
	LookAheadActors.Reset();
	Super::EndPlay(EndPlayReason);
}

AVoxelWorld* AAstrosolCharacter::FindVoxelWorld() const
{
	if (CachedVoxelWorld.IsValid() && CachedVoxelWorld->IsCreated())
	{
		return CachedVoxelWorld.Get();
	}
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

void AAstrosolCharacter::BeginSpawnHold()
{
	bSpawnHeld = true;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		Movement->GravityScale = 0.0f;
	}
}

// PROTECTED FIX: spawn hold waits only for collision. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Spawn hold releases as soon as a downward capsule sweep hits voxel terrain collision. Do
// not also wait for a visible mesh, mesh section counts, or the remaining mesh queue.
// Earlier extra checks kept the player frozen after the ground was ready. Do not release
// on a timer.
bool AAstrosolCharacter::GroundCollisionReady()
{
	UWorld* World = GetWorld();
	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	if (!World || !VoxelWorld || !VoxelWorld->IsCreated())
	{
		return false;
	}

	const AstrosolSpawnHold::FSweepSetup Sweep = AstrosolSpawnHold::MakeSweep(*this, VoxelInvoker);
	FHitResult Hit;
	return AstrosolSpawnHold::FindVoxelGround(World, this, Sweep, Hit, nullptr);
}

// PROTECTED FIX: refresh invokers after world create. Keep this fix; see "Protected fixes" in GAME_RULES.md.
// Invokers read before the voxel world exists publish no spawn bounds. Without this
// refresh the ground under the player did not load.
void AAstrosolCharacter::RefreshPlayInvokersAfterWorldCreated()
{
	if (bRefreshedInvokersAfterWorldCreate)
	{
		return;
	}
	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return;
	}
	if (VoxelInvoker)
	{
		VoxelInvoker->bSpawnHold = true;
		VoxelInvoker->PrepareSpawnLoadAfterWorldCreated();
	}
	if (NearVoxelInvoker)
	{
		NearVoxelInvoker->bSpawnHold = true;
		NearVoxelInvoker->RefreshInvoker();
	}
	bRefreshedInvokersAfterWorldCreate = true;
}

void AAstrosolCharacter::ReleaseSpawnHold()
{
	if (!bSpawnHeld)
	{
		return;
	}
	bSpawnHeld = false;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
		Movement->GravityScale = SavedGravityScale;
	}

	float HeldSeconds = 0.0f;
	if (UWorld* World = GetWorld())
	{
		if (SpawnHoldStartSeconds >= 0.0f)
		{
			HeldSeconds = World->GetTimeSeconds() - SpawnHoldStartSeconds;
		}
	}
	int32 RemainingMeshTasks = -1;
	if (AVoxelWorld* VoxelWorld = FindVoxelWorld())
	{
		if (VoxelWorld->IsCreated())
		{
			RemainingMeshTasks = VoxelWorld->GetRenderer().GetTaskCount();
		}
	}
	AstrosolLogFailure(
		TEXT("AstrosolCharacter spawn hold release"),
		TEXT("AAstrosolCharacter::ReleaseSpawnHold"),
		FString::Printf(
			TEXT("Capsule sweep hit voxel terrain collision, so spawn hold released gravity and movement after %.2f s with %d mesh tasks remaining"),
			HeldSeconds,
			RemainingMeshTasks));
}

void AAstrosolCharacter::LogFirstVoxelMeshIfNeeded()
{
	if (bLoggedFirstVoxelMesh)
	{
		return;
	}

	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	if (!VoxelWorld || !VoxelWorld->IsCreated())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World && VoxelWorldCreatedSeconds < 0.0f)
	{
		VoxelWorldCreatedSeconds = World->GetTimeSeconds();
	}

	bool bHaveMesh = false;
	VoxelWorld->GetRenderer().ApplyToAllMeshes([&](UVoxelProceduralMeshComponent&)
	{
		bHaveMesh = true;
	});
	if (!bHaveMesh)
	{
		return;
	}

	const float SecondsSinceCreate = (World && VoxelWorldCreatedSeconds >= 0.0f)
		? World->GetTimeSeconds() - VoxelWorldCreatedSeconds
		: 0.0f;
	AstrosolLogFailure(
		TEXT("AstrosolCharacter first voxel mesh"),
		TEXT("AAstrosolCharacter::LogFirstVoxelMeshIfNeeded"),
		FString::Printf(
			TEXT("First voxel mesh existed %.2f s after world create with %d mesh tasks remaining"),
			SecondsSinceCreate,
			VoxelWorld->GetRenderer().GetTaskCount()));
	bLoggedFirstVoxelMesh = true;
}

void AAstrosolCharacter::LogSpawnHoldTimeoutIfNeeded()
{
	if (bLoggedSpawnHoldTimeout || !bSpawnHeld)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (SpawnHoldStartSeconds < 0.0f)
	{
		SpawnHoldStartSeconds = World->GetTimeSeconds();
	}
	const float HeldSeconds = World->GetTimeSeconds() - SpawnHoldStartSeconds;
	if (HeldSeconds < 8.0f)
	{
		return;
	}

	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	FString Missing = TEXT("world not created");
	int32 RemainingMeshTasks = -1;
	FString CollisionsEnabledText = TEXT("unavailable");

	if (VoxelWorld && VoxelWorld->IsCreated())
	{
		RemainingMeshTasks = VoxelWorld->GetRenderer().GetTaskCount();

		FIntVector Underfoot = VoxelWorld->GlobalToLocal(GetActorLocation());
		if (VoxelInvoker && VoxelInvoker->HasCachedSpawnSurface())
		{
			Underfoot.Z = FMath::FloorToInt(VoxelInvoker->GetCachedSpawnSurfaceZ());
		}
		uint8 CollisionLOD = 0;
		const bool bCollisionsEnabled = VoxelWorld->GetLODManager().AreCollisionsEnabled(Underfoot, CollisionLOD);
		CollisionsEnabledText = bCollisionsEnabled ? TEXT("enabled") : TEXT("disabled");

		const AstrosolSpawnHold::FSweepSetup Sweep = AstrosolSpawnHold::MakeSweep(*this, VoxelInvoker);
		FHitResult Hit;
		FString SweepMiss;
		if (AstrosolSpawnHold::FindVoxelGround(World, this, Sweep, Hit, &SweepMiss))
		{
			Missing = TEXT("voxel terrain collision was hit, but spawn hold was still held");
		}
		else
		{
			Missing = SweepMiss;
		}
	}

	AstrosolLogFailure(
		TEXT("AstrosolCharacter spawn hold timeout"),
		TEXT("AAstrosolCharacter::LogSpawnHoldTimeoutIfNeeded"),
		FString::Printf(
			TEXT("Spawn hold still held after %.2f s: %s. Remaining mesh tasks %d. LOD collisions at underfoot surface %s"),
			HeldSeconds,
			*Missing,
			RemainingMeshTasks,
			*CollisionsEnabledText));
	bLoggedSpawnHoldTimeout = true;
}

bool AAstrosolCharacter::PlayerIsUnderground() const
{
	const float SurfaceCm = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("column_depth"), 2000)) * 100.0f;
	const float EnterCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_underground_enter_m"), 12.0f), 2.0f) * 100.0f;
	if (GetActorLocation().Z >= SurfaceCm - EnterCm)
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}

	const FVector Start = GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
	const FVector End = Start + FVector(0.0f, 0.0f, 20000.0f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolSkyCheck), false, this);
	if (UAstrosolRockField* RockField = UAstrosolRockField::Get(this))
	{
		if (AActor* RockActor = RockField->GetRockActor())
		{
			Params.AddIgnoredActor(RockActor);
		}
	}
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)
		|| World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params);
	if (!bHit)
	{
		// Collision covers only a short box, so a high cave roof can be missed.
		// Look for that roof in the voxel data. A player in open air deeper than
		// the surface columns load also needs the underground neighborhood.
		AVoxelWorld* VoxelWorld = FindVoxelWorld();
		if (AstrosolCaveStream::CaveOpenings(VoxelWorld))
		{
			const FAstrosolMoonGeneratorInstance* Generator = AstrosolCaveStream::MoonGenerator(VoxelWorld);
			const FVoxelVector Local = VoxelWorld->GlobalToLocalFloat(GetActorLocation());
			const float SurfaceZ = Generator->SampleHeightUncached(Local.X, Local.Y);
			const float Below = SurfaceZ - static_cast<float>(Local.Z);
			const float LoadDepth = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_surface_load_depth_m"), 64.0f), 8.0f);
			if (Below > LoadDepth)
			{
				return true;
			}
			for (float Up = 4.0f; Up < Below; Up += 4.0f)
			{
				if (AstrosolCaveStream::IsSolid(VoxelWorld, Start + FVector(0.0, 0.0, Up * VoxelWorld->VoxelSize)))
				{
					return true;
				}
			}
		}
		return false;
	}
	const AActor* HitActor = Hit.GetActor();
	return HitActor && HitActor->IsA(AVoxelWorld::StaticClass());
}

void AAstrosolCharacter::UpdateTunnelLookAhead()
{
	UWorld* World = GetWorld();
	AVoxelWorld* VoxelWorld = FindVoxelWorld();
	if (!World || !VoxelWorld || !VoxelWorld->IsCreated() || !FirstPersonCamera)
	{
		return;
	}

	const float RangeCm = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("stream_tunnel_lookahead_m"), 64.0f), 8.0f) * 100.0f;
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector Dir = FirstPersonCamera->GetForwardVector().GetSafeNormal();
	const float SurfaceCm = static_cast<float>(AstrosolGameConfig::GetInt(TEXT("column_depth"), 2000)) * 100.0f;
	TArray<FVector> OpenPoints;
	const int32 Steps = 8;
	const bool bCaves = AstrosolCaveStream::CaveOpenings(VoxelWorld) != nullptr;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const FVector Point = Start + Dir * (RangeCm * static_cast<float>(Step) / static_cast<float>(Steps));
		if (Point.Z > SurfaceCm + 200.0f)
		{
			break;
		}
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolTunnelLookAhead), false, this);
		if (UAstrosolRockField* RockField = UAstrosolRockField::Get(this))
		{
			if (AActor* RockActor = RockField->GetRockActor())
			{
				Params.AddIgnoredActor(RockActor);
			}
		}
		const bool bHit = World->LineTraceSingleByChannel(Hit, Start, Point, ECC_Visibility, Params)
			|| World->LineTraceSingleByChannel(Hit, Start, Point, ECC_WorldStatic, Params);
		if (bHit && Hit.bBlockingHit)
		{
			break;
		}
		// Collision only covers a short box. Past it, stop where the terrain is solid.
		if (bCaves && AstrosolCaveStream::IsSolid(VoxelWorld, Point))
		{
			break;
		}
		if (Point.Z < SurfaceCm - 200.0f)
		{
			OpenPoints.Add(Point);
		}
	}

	while (LookAheadActors.Num() > OpenPoints.Num())
	{
		const int32 Last = LookAheadActors.Num() - 1;
		if (LookAheadActors[Last].IsValid())
		{
			LookAheadActors[Last]->Destroy();
		}
		LookAheadActors.RemoveAt(Last);
	}

	for (int32 Index = 0; Index < OpenPoints.Num(); ++Index)
	{
		AActor* Actor = LookAheadActors.IsValidIndex(Index) ? LookAheadActors[Index].Get() : nullptr;
		if (!Actor)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Actor = World->SpawnActor<AActor>(AActor::StaticClass(), OpenPoints[Index], FRotator::ZeroRotator, SpawnParams);
			if (!Actor)
			{
				AstrosolLogFailure(
					TEXT("AstrosolCharacter tunnel look-ahead"),
					TEXT("AAstrosolCharacter::UpdateTunnelLookAhead"),
					TEXT("Could not spawn a look-ahead invoker actor"));
				continue;
			}
			UAstrosolMoonInvokerComponent* Invoker = NewObject<UAstrosolMoonInvokerComponent>(Actor, TEXT("LookAheadInvoker"));
			if (!Invoker)
			{
				AstrosolLogFailure(
					TEXT("AstrosolCharacter tunnel look-ahead"),
					TEXT("AAstrosolCharacter::UpdateTunnelLookAhead"),
					TEXT("Could not create a look-ahead invoker"));
				Actor->Destroy();
				continue;
			}
			Actor->SetRootComponent(Invoker);
			Invoker->ApplyConfig();
			Invoker->bUseForLOD = true;
			Invoker->bUseForCollisions = false;
			Invoker->bSpawnHold = false;
			Invoker->bForceNeighborhood = true;
			Invoker->bUnderground = true;
			// PROTECTED FIX: register look-ahead invokers once. Keep this fix; see "Protected fixes" in GAME_RULES.md.
			// Apply settings first, register once, and enable only if registering did not. Enabling
			// twice raised Voxel Plugin errors when stopping play.
			Invoker->RegisterComponent();
			if (!Invoker->IsInvokerEnabled())
			{
				Invoker->EnableInvoker();
			}
			if (LookAheadActors.IsValidIndex(Index))
			{
				LookAheadActors[Index] = Actor;
			}
			else
			{
				LookAheadActors.Add(Actor);
			}
		}
		Actor->SetActorLocation(OpenPoints[Index]);
	}
}

void AAstrosolCharacter::TickWorldStream()
{
	if (AVoxelWorld* VoxelWorld = FindVoxelWorld())
	{
		CachedVoxelWorld = VoxelWorld;
	}
	LogFirstVoxelMeshIfNeeded();
	if (bSpawnHeld)
	{
		BeginSpawnHold();
		RefreshPlayInvokersAfterWorldCreated();
	}
	const bool bNowUnderground = !bSpawnHeld && PlayerIsUnderground();
	if (VoxelInvoker)
	{
		VoxelInvoker->bSpawnHold = bSpawnHeld;
		VoxelInvoker->bUnderground = bNowUnderground;
		if (VoxelInvoker->bSpawnHold != bLastSpawnHold || VoxelInvoker->bUnderground != bLastUnderground)
		{
			VoxelInvoker->RefreshInvoker();
		}
	}
	if (NearVoxelInvoker)
	{
		NearVoxelInvoker->bSpawnHold = bSpawnHeld;
		NearVoxelInvoker->bUnderground = bNowUnderground;
		NearVoxelInvoker->bNearDeepLoad = true;
		if (NearVoxelInvoker->bSpawnHold != bLastSpawnHold || NearVoxelInvoker->bUnderground != bLastUnderground)
		{
			NearVoxelInvoker->RefreshInvoker();
		}
	}
	bLastSpawnHold = bSpawnHeld;
	bLastUnderground = bNowUnderground;
	if (bSpawnHeld)
	{
		if (GroundCollisionReady())
		{
			ReleaseSpawnHold();
			if (VoxelInvoker)
			{
				VoxelInvoker->bSpawnHold = false;
				VoxelInvoker->bUnderground = PlayerIsUnderground();
				VoxelInvoker->RefreshInvoker();
				bLastSpawnHold = false;
				bLastUnderground = VoxelInvoker->bUnderground;
			}
			if (NearVoxelInvoker)
			{
				NearVoxelInvoker->bSpawnHold = false;
				NearVoxelInvoker->bUnderground = PlayerIsUnderground();
				NearVoxelInvoker->RefreshInvoker();
			}
			if (bLoadGroundHold)
			{
				bLoadGroundHold = false;
				const AstrosolSpawnHold::FSweepSetup Sweep = AstrosolSpawnHold::MakeSweep(*this, VoxelInvoker);
				FHitResult GroundHit;
				if (GetWorld() && AstrosolSpawnHold::FindVoxelGround(GetWorld(), this, Sweep, GroundHit, nullptr))
				{
					const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.0f;
					const float FeetZ = GetActorLocation().Z - HalfHeight;
					const float BuriedCm = GroundHit.ImpactPoint.Z - FeetZ;
					if (BuriedCm > 8.0f && BuriedCm < 300.0f)
					{
						FVector Lifted = GetActorLocation();
						Lifted.Z = GroundHit.ImpactPoint.Z + HalfHeight + 2.0f;
						SetActorLocation(Lifted, false, nullptr, ETeleportType::TeleportPhysics);
					}
				}
				SetActorEnableCollision(true);
				bIgnoreSpawnLand = false;
				return;
			}
			if (bMainMenuOpen)
			{
				return;
			}
			if (bLoadPending)
			{
				BeginLoadedRun();
			}
			else
			{
				StartDropPod();
			}
		}
		else
		{
			LogSpawnHoldTimeoutIfNeeded();
		}
		return;
	}
	UpdateTunnelLookAhead();
}

void AAstrosolCharacter::LogSpawnViewIfUnexpected()
{
	if (!FirstPersonCamera)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter spawn camera"),
			TEXT("AAstrosolCharacter::LogSpawnViewIfUnexpected"),
			TEXT("First-person camera is missing"));
		return;
	}

	const FVector CameraLocation = FirstPersonCamera->GetComponentLocation();
	if (CameraLocation.Z < 100.f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter spawn height"),
			TEXT("AAstrosolCharacter::LogSpawnViewIfUnexpected"),
			FString::Printf(
				TEXT("Camera Z=%.1f actor Z=%.1f. Spawned too close to or below the sky ground plane."),
				CameraLocation.Z,
				GetActorLocation().Z));
	}
}

void AAstrosolCharacter::EnsureRuntimeInput()
{
	if (MoveAction && LookAction && JumpAction && InventoryAction && UseAction && CheatAction && DefaultMappingContext)
	{
		return;
	}

	MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move"));
	LookAction = NewObject<UInputAction>(this, TEXT("IA_Look"));
	JumpAction = NewObject<UInputAction>(this, TEXT("IA_Jump"));
	InventoryAction = NewObject<UInputAction>(this, TEXT("IA_Inventory"));
	UseAction = NewObject<UInputAction>(this, TEXT("IA_Use"));
	CheatAction = NewObject<UInputAction>(this, TEXT("IA_Cheat"));
	DefaultMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Default"));

	if (!MoveAction || !LookAction || !JumpAction || !InventoryAction || !UseAction || !CheatAction || !DefaultMappingContext)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter input assets"),
			TEXT("AAstrosolCharacter::EnsureRuntimeInput"),
			TEXT("Failed to create runtime Enhanced Input actions or mapping context"));
		return;
	}

	MoveAction->ValueType = EInputActionValueType::Axis2D;
	MoveAction->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
	LookAction->ValueType = EInputActionValueType::Axis2D;
	JumpAction->ValueType = EInputActionValueType::Boolean;
	InventoryAction->ValueType = EInputActionValueType::Boolean;
	UseAction->ValueType = EInputActionValueType::Boolean;
	CheatAction->ValueType = EInputActionValueType::Boolean;
	CheatAction->bConsumeInput = true;

	DefaultMappingContext->MapKey(MoveAction, AstrosolGameConfig::GetBind(TEXT("move_right"), EKeys::D));

	{
		FEnhancedActionKeyMapping& Mapping = DefaultMappingContext->MapKey(MoveAction, AstrosolGameConfig::GetBind(TEXT("move_left"), EKeys::A));
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(DefaultMappingContext);
		Negate->bY = false;
		Negate->bZ = false;
		Mapping.Modifiers.Add(Negate);
	}

	{
		FEnhancedActionKeyMapping& Mapping = DefaultMappingContext->MapKey(MoveAction, AstrosolGameConfig::GetBind(TEXT("move_forward"), EKeys::W));
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(DefaultMappingContext);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
	}

	{
		FEnhancedActionKeyMapping& Mapping = DefaultMappingContext->MapKey(MoveAction, AstrosolGameConfig::GetBind(TEXT("move_back"), EKeys::S));
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(DefaultMappingContext);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);

		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(DefaultMappingContext);
		Mapping.Modifiers.Add(Negate);
	}

	{
		FEnhancedActionKeyMapping& Mapping = DefaultMappingContext->MapKey(LookAction, EKeys::Mouse2D);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(DefaultMappingContext);
		Negate->bX = false;
		Negate->bZ = false;
		Mapping.Modifiers.Add(Negate);
	}

	DefaultMappingContext->MapKey(JumpAction, AstrosolGameConfig::GetBind(TEXT("jump"), EKeys::SpaceBar));
	DefaultMappingContext->MapKey(InventoryAction, AstrosolGameConfig::GetBind(TEXT("toggle_inventory"), EKeys::Tab));
	DefaultMappingContext->MapKey(UseAction, AstrosolGameConfig::GetBind(TEXT("mine"), EKeys::LeftMouseButton));
	DefaultMappingContext->MapKey(CheatAction, AstrosolGameConfig::GetBind(TEXT("toggle_cheat"), EKeys::Slash));
	DefaultMappingContext->MapKey(CheatAction, AstrosolGameConfig::GetBind(TEXT("toggle_cheat_alt"), EKeys::F1));
}

void AAstrosolCharacter::AddDefaultMappingContext()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter mapping context"),
			TEXT("AAstrosolCharacter::AddDefaultMappingContext"),
			TEXT("Character has no player controller"));
		return;
	}

	if (!PlayerController->IsLocalPlayerController())
	{
		return;
	}

	ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();
	if (!LocalPlayer)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter mapping context"),
			TEXT("AAstrosolCharacter::AddDefaultMappingContext"),
			TEXT("Local player controller has no local player"));
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
	if (!Subsystem)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter mapping context"),
			TEXT("AAstrosolCharacter::AddDefaultMappingContext"),
			TEXT("Enhanced Input local player subsystem is missing"));
		return;
	}

	if (!DefaultMappingContext)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter mapping context"),
			TEXT("AAstrosolCharacter::AddDefaultMappingContext"),
			TEXT("Default mapping context was not created"));
		return;
	}

	if (!Subsystem->HasMappingContext(DefaultMappingContext))
	{
		Subsystem->AddMappingContext(DefaultMappingContext, 0);
	}
}

void AAstrosolCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	EnsureRuntimeInput();
	AddDefaultMappingContext();
	BindGroupedKeys(PlayerInputComponent);

	const FKey CheatKey = AstrosolGameConfig::GetBind(TEXT("toggle_cheat"), EKeys::Slash);
	FInputKeyBinding& CheatKeyBind = PlayerInputComponent->BindKey(CheatKey, IE_Pressed, this, &AAstrosolCharacter::ToggleCheatMenu);
	CheatKeyBind.bConsumeInput = true;
	CheatKeyBind.bExecuteWhenPaused = true;
	const FKey CheatAltKey = AstrosolGameConfig::GetBind(TEXT("toggle_cheat_alt"), EKeys::F1);
	if (CheatAltKey != CheatKey)
	{
		FInputKeyBinding& CheatAltBind = PlayerInputComponent->BindKey(CheatAltKey, IE_Pressed, this, &AAstrosolCharacter::ToggleCheatMenu);
		CheatAltBind.bConsumeInput = true;
		CheatAltBind.bExecuteWhenPaused = true;
	}

	const FKey WristKey = AstrosolGameConfig::GetBind(TEXT("wrist_display"), EKeys::Q);
	FInputKeyBinding& WristPressBind = PlayerInputComponent->BindKey(WristKey, IE_Pressed, this, &AAstrosolCharacter::WristPressed);
	WristPressBind.bConsumeInput = false;
	FInputKeyBinding& WristReleaseBind = PlayerInputComponent->BindKey(WristKey, IE_Released, this, &AAstrosolCharacter::WristReleased);
	WristReleaseBind.bConsumeInput = false;
	WristReleaseBind.bExecuteWhenPaused = true;
	SprintKey = AstrosolGameConfig::GetBind(TEXT("sprint"), EKeys::LeftShift);
	PlayerInputComponent->BindKey(SprintKey, IE_Pressed, this, &AAstrosolCharacter::SprintPressed).bConsumeInput = false;
	PlayerInputComponent->BindKey(SprintKey, IE_Released, this, &AAstrosolCharacter::SprintReleased).bConsumeInput = false;

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInputComponent)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter input component"),
			TEXT("AAstrosolCharacter::SetupPlayerInputComponent"),
			TEXT("Player input component is not an Enhanced Input component"));
		BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("flashlight"), EKeys::F), &AAstrosolCharacter::ToggleFlashlight);
		BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("toggle_jump_jet"), EKeys::C), &AAstrosolCharacter::ToggleJumpJet);
		BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("toggle_sunshade"), EKeys::H), &AAstrosolCharacter::ToggleVisor);
			return;
	}

	EnhancedInputComponent->BindDebugKey(CheatKey, IE_Pressed, this, &AAstrosolCharacter::HandleCheatMenuDebugKey, true);
	if (CheatAltKey != CheatKey)
	{
		EnhancedInputComponent->BindDebugKey(CheatAltKey, IE_Pressed, this, &AAstrosolCharacter::HandleCheatMenuDebugKey, true);
	}

	if (!MoveAction || !LookAction || !JumpAction || !InventoryAction || !UseAction || !CheatAction)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter input bind"),
			TEXT("AAstrosolCharacter::SetupPlayerInputComponent"),
			TEXT("Move, look, jump, inventory, use, or cheat action is missing"));
		BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("flashlight"), EKeys::F), &AAstrosolCharacter::ToggleFlashlight);
		BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("toggle_jump_jet"), EKeys::C), &AAstrosolCharacter::ToggleJumpJet);
		BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("toggle_sunshade"), EKeys::H), &AAstrosolCharacter::ToggleVisor);
			return;
	}

	EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AAstrosolCharacter::MoveInput);
	EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AAstrosolCharacter::LookInput);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AAstrosolCharacter::JumpStarted);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &AAstrosolCharacter::JumpCompleted);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Canceled, this, &AAstrosolCharacter::JumpCompleted);
	EnhancedInputComponent->BindAction(InventoryAction, ETriggerEvent::Started, this, &AAstrosolCharacter::ToggleInventory);
	EnhancedInputComponent->BindAction(UseAction, ETriggerEvent::Started, this, &AAstrosolCharacter::UseSelectedItem);
	EnhancedInputComponent->BindAction(UseAction, ETriggerEvent::Completed, this, &AAstrosolCharacter::UseSelectedItemReleased);
	EnhancedInputComponent->BindAction(CheatAction, ETriggerEvent::Started, this, &AAstrosolCharacter::ToggleCheatMenu);

	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("flashlight"), EKeys::F), &AAstrosolCharacter::ToggleFlashlight);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("toggle_jump_jet"), EKeys::C), &AAstrosolCharacter::ToggleJumpJet);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("toggle_sunshade"), EKeys::H), &AAstrosolCharacter::ToggleVisor);
	const FKey EjectKey = AstrosolGameConfig::GetBind(TEXT("eject"), EKeys::E);
	const FKey InteractKey = AstrosolGameConfig::GetBind(TEXT("interact"), EKeys::E);
	if (EjectKey == InteractKey)
	{
		BindPlayKey(PlayerInputComponent, EjectKey, &AAstrosolCharacter::EjectOrInteractPressed);
	}
	else
	{
		BindPlayKey(PlayerInputComponent, EjectKey, &AAstrosolCharacter::EjectPressed);
		BindPlayKey(PlayerInputComponent, InteractKey, &AAstrosolCharacter::InteractPressed);
	}
	const FKey PlaceKey = AstrosolGameConfig::GetBind(TEXT("place"), EKeys::RightMouseButton);
	BindPlayKey(PlayerInputComponent, PlaceKey, &AAstrosolCharacter::PlaceStarted);
	PlayerInputComponent->BindKey(PlaceKey, IE_Released, this, &AAstrosolCharacter::PlaceCompleted);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_1"), EKeys::One), &AAstrosolCharacter::Hotbar1);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_2"), EKeys::Two), &AAstrosolCharacter::Hotbar2);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_3"), EKeys::Three), &AAstrosolCharacter::Hotbar3);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_4"), EKeys::Four), &AAstrosolCharacter::Hotbar4);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_5"), EKeys::Five), &AAstrosolCharacter::Hotbar5);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_6"), EKeys::Six), &AAstrosolCharacter::Hotbar6);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_7"), EKeys::Seven), &AAstrosolCharacter::Hotbar7);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_8"), EKeys::Eight), &AAstrosolCharacter::Hotbar8);
	BindPlayKey(PlayerInputComponent, AstrosolGameConfig::GetBind(TEXT("slot_9"), EKeys::Nine), &AAstrosolCharacter::Hotbar9);
}

void AAstrosolCharacter::EnsureHud()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !PlayerController->IsLocalPlayerController())
	{
		return;
	}

	if (!HudWidget)
	{
		HudWidget = CreateWidget<UAstrosolHudWidget>(PlayerController, UAstrosolHudWidget::StaticClass());
		if (!HudWidget)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter HUD"),
				TEXT("AAstrosolCharacter::EnsureHud"),
				TEXT("Failed to create the HUD widget"));
			return;
		}
		HudWidget->SetOwnerCharacter(this);
		HudWidget->AddToViewport(10);
	}

	if (!InventoryWidget)
	{
		InventoryWidget = CreateWidget<UAstrosolInventoryWidget>(PlayerController, UAstrosolInventoryWidget::StaticClass());
		if (!InventoryWidget)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter inventory widget"),
				TEXT("AAstrosolCharacter::EnsureHud"),
				TEXT("Failed to create the inventory widget"));
			return;
		}
		InventoryWidget->SetOwnerCharacter(this);
	}

	if (!CheatWidget)
	{
		CheatWidget = CreateWidget<UAstrosolCheatWidget>(PlayerController, UAstrosolCheatWidget::StaticClass());
		if (!CheatWidget)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter cheat widget"),
				TEXT("AAstrosolCharacter::EnsureHud"),
				TEXT("Failed to create the cheat widget"));
			return;
		}
		CheatWidget->SetOwnerCharacter(this);
	}
}

void AAstrosolCharacter::RefreshOpenUi()
{
	if (!HudWidget)
	{
		EnsureHud();
	}
	if (HudWidget)
	{
		HudWidget->RefreshHud();
	}
	if (Suit)
	{
		Suit->RefreshWrist();
	}
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->UpdateSuitSounds(*this);
	}
	if (bInventoryOpen && InventoryWidget)
	{
		InventoryWidget->RefreshInventory();
	}
	if (bCheatMenuOpen && CheatWidget)
	{
		CheatWidget->RefreshCheatMenu();
	}
}

bool AAstrosolCharacter::HasFocusedCheatStatField() const
{
	return CheatWidget && CheatWidget->HasFocusedStatField();
}

void AAstrosolCharacter::ToggleInventory()
{
	if (AstrosolControls::IsTaken(TakenInventoryKey))
	{
		return;
	}
	// Inside the pod only a container can be open, and this key may close it.
	if (bDropPodControlsLocked && !bInventoryOpen)
	{
		return;
	}
	if (Inventory)
	{
		Inventory->SetCraftStation(FName(TEXT("suit")));
	}
	SetInventoryOpen(!bInventoryOpen);
}

void AAstrosolCharacter::OpenMachine(AAstrosolMachine* Machine)
{
	EnsureHud();
	if (!Machine || !Inventory || !InventoryWidget)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter open machine"),
			TEXT("AAstrosolCharacter::OpenMachine"),
			TEXT("Machine, inventory, or inventory widget is missing"));
		return;
	}
	Inventory->OpenMachine(Machine);
	SetInventoryOpen(true);
	if (!bInventoryOpen)
	{
		Inventory->CloseMachine();
		Inventory->CloseContainer();
	}
}

void AAstrosolCharacter::OpenContainer(UAstrosolContainerComponent* Container)
{
	EnsureHud();
	if (!Container || !Inventory || !InventoryWidget)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter open container"),
			TEXT("AAstrosolCharacter::OpenContainer"),
			TEXT("Container, inventory, or inventory widget is missing"));
		return;
	}
	Inventory->OpenContainer(Container);
	SetInventoryOpen(true);
	if (!bInventoryOpen)
	{
		Inventory->CloseContainer();
	}
}

void AAstrosolCharacter::SetInventoryOpen(bool bOpen)
{
	EnsureHud();
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !InventoryWidget)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter inventory toggle"),
			TEXT("AAstrosolCharacter::SetInventoryOpen"),
			TEXT("Player controller or inventory widget is missing"));
		return;
	}

	if (bInventoryOpen != bOpen)
	{
		if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
		{
			Board->PlayInventory(bOpen);
		}
	}
	bInventoryOpen = bOpen;
	if (bInventoryOpen)
	{
		bSprintHeld = false;
		ApplyUphillWalkSpeed();
	}
	if (bInventoryOpen)
	{
		SetWristRaised(false);
	}
	if (Mining)
	{
		Mining->StopMiningInput();
	}
	if (bInventoryOpen)
	{
		InventoryWidget->SetOwnerCharacter(this);
		if (!InventoryWidget->IsInViewport())
		{
			InventoryWidget->AddToViewport(20);
		}
		InventoryWidget->StartListening();
		InventoryWidget->RefreshInventory();
	}
	else
	{
		InventoryWidget->StopListening();
		InventoryWidget->RemoveFromParent();
		if (Inventory)
		{
			Inventory->CloseMachine();
			Inventory->CloseContainer();
		}
	}
	ApplyCursorMode();
	if (AAstrosolDropPod* Pod = DropPod.Get())
	{
		Pod->UpdateLockerPrompt();
	}
}

void AAstrosolCharacter::CloseInventory()
{
	SetInventoryOpen(false);
}

void AAstrosolCharacter::ToggleCheatMenu()
{
	if (bPauseOpen)
	{
		return;
	}
	if (LastCheatToggleFrame == GFrameCounter)
	{
		return;
	}
	LastCheatToggleFrame = GFrameCounter;
	SetCheatMenuOpen(!bCheatMenuOpen);
}

void AAstrosolCharacter::HandleCheatMenuDebugKey(FKey Key, FInputActionValue Value)
{
	(void)Value;
	const FKey CheatKey = AstrosolGameConfig::GetBind(TEXT("toggle_cheat"), EKeys::Slash);
	const FKey CheatAltKey = AstrosolGameConfig::GetBind(TEXT("toggle_cheat_alt"), EKeys::F1);
	if (Key != CheatKey && Key != CheatAltKey)
	{
		return;
	}
	ToggleCheatMenu();
}

bool AAstrosolCharacter::CanUseJumpJet() const
{
	if (bSpawnHeld || bDropPodControlsLocked || IsFallDamageLocked() || bInventoryOpen || bCheatMenuOpen
		|| (DevTools && DevTools->IsFlying()))
	{
		return false;
	}

	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return false;
	}

	const EMovementMode Mode = Movement->MovementMode;
	return Mode == MOVE_Walking || Mode == MOVE_NavWalking || Mode == MOVE_Falling;
}

void AAstrosolCharacter::ToggleJumpJet()
{
	if (HasFocusedCheatStatField() || bInventoryOpen || bCheatMenuOpen || bSpawnHeld || bDropPodControlsLocked || IsFallDamageLocked())
	{
		return;
	}
	if (!JumpJet)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter jump jet toggle"),
			TEXT("AAstrosolCharacter::ToggleJumpJet"),
			TEXT("Jump jet component is missing"));
		return;
	}
	JumpJet->Toggle();
}

void AAstrosolCharacter::ToggleFlashlight()
{
	if (HasFocusedCheatStatField())
	{
		return;
	}

	if (!Flashlight)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter flashlight toggle"),
			TEXT("AAstrosolCharacter::ToggleFlashlight"),
			TEXT("Flashlight component is missing"));
		return;
	}

	Flashlight->Toggle();
}

void AAstrosolCharacter::ToggleVisor()
{
	if (HasFocusedCheatStatField() || bInventoryOpen || bCheatMenuOpen)
	{
		return;
	}
	if (!Suit)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter visor toggle"),
			TEXT("AAstrosolCharacter::ToggleVisor"),
			TEXT("Suit component is missing"));
		return;
	}
	Suit->TryToggleVisor();
}

void AAstrosolCharacter::WristPressed()
{
	if (Suit && !bInventoryOpen && !bCheatMenuOpen && !bDropPodControlsLocked)
	{
		Suit->SetWristHeld(true);
	}
}

void AAstrosolCharacter::WristReleased()
{
	if (Suit)
	{
		Suit->SetWristHeld(false);
	}
}

void AAstrosolCharacter::SetWristCursor(bool bActive)
{
	if (bActive && (bInventoryOpen || bCheatMenuOpen || bDropPodControlsLocked || IsFallDamageLocked()))
	{
		bActive = false;
		bWristCursorWanted = false;
	}
	if (bWristCursor == bActive)
	{
		return;
	}
	bWristCursor = bActive;
	if (bWristCursor && Mining)
	{
		Mining->StopMiningInput();
	}
	ApplyCursorMode();
}

void AAstrosolCharacter::SetCheatMenuOpen(bool bOpen)
{
	EnsureHud();
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController || !CheatWidget)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter cheat toggle"),
			TEXT("AAstrosolCharacter::SetCheatMenuOpen"),
			TEXT("Player controller or cheat widget is missing"));
		return;
	}

	if (!bOpen && CheatWidget)
	{
		CheatWidget->CommitFocusedStat();
	}

	bCheatMenuOpen = bOpen;
	if (bCheatMenuOpen)
	{
		bSprintHeld = false;
		ApplyUphillWalkSpeed();
	}
	if (bCheatMenuOpen)
	{
		SetWristRaised(false);
	}
	if (Mining)
	{
		Mining->StopMiningInput();
	}
	if (bCheatMenuOpen)
	{
		CheatWidget->SetOwnerCharacter(this);
		if (!CheatWidget->IsInViewport())
		{
			CheatWidget->AddToViewport(100);
		}
		if (!CheatWidget->IsInViewport())
		{
			AstrosolLogFailure(
				TEXT("AstrosolCharacter cheat viewport"),
				TEXT("AAstrosolCharacter::SetCheatMenuOpen"),
				TEXT("AddToViewport did not put the cheat menu on the viewport"));
		}
		CheatWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		CheatWidget->SetRenderOpacity(1.0f);
		CheatWidget->ForceLayoutPrepass();
		CheatWidget->RefreshCheatMenu();
	}
	else if (CheatWidget->IsInViewport())
	{
		CheatWidget->RemoveFromParent();
	}
	ApplyCursorMode();
}

void AAstrosolCharacter::ApplyCursorMode()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter cursor"),
			TEXT("AAstrosolCharacter::ApplyCursorMode"),
			TEXT("Character has no player controller"));
		return;
	}

	if (HudWidget)
	{
		ESlateVisibility HudVisibility = ESlateVisibility::SelfHitTestInvisible;
		if (bInventoryOpen)
		{
			HudVisibility = ESlateVisibility::Visible;
		}
		else if (bWristCursor)
		{
			// Hotbar slots stay Visible, so the whole HUD must ignore hits while the wrist owns the mouse.
			HudVisibility = ESlateVisibility::HitTestInvisible;
		}
		HudWidget->SetVisibility(HudVisibility);
		if (bInventoryOpen && HudWidget->IsInViewport())
		{
			HudWidget->RemoveFromParent();
			HudWidget->AddToViewport(25);
		}
		else if (!bInventoryOpen && HudWidget->IsInViewport())
		{
			HudWidget->RemoveFromParent();
			HudWidget->AddToViewport(10);
		}
	}

	if (bInventoryOpen || bCheatMenuOpen || bWristCursor || bPauseOpen || bMainMenuOpen)
	{
		const bool bCursorWasHidden = !PlayerController->bShowMouseCursor;
		PlayerController->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		// Leave Slate unfocused so Q release still reaches the character.
		InputMode.SetWidgetToFocus(nullptr);
		PlayerController->SetInputMode(InputMode);

		if (bCursorWasHidden)
		{
			bool bPlaced = false;
			if (bWristCursor && !bInventoryOpen && !bCheatMenuOpen && Suit)
			{
				FVector2D Screen;
				if (Suit->ProjectWristScreen(PlayerController, Screen))
				{
					PlayerController->SetMouseLocation(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
					bPlaced = true;
				}
			}
			if (!bPlaced)
			{
				int32 SizeX = 0;
				int32 SizeY = 0;
				PlayerController->GetViewportSize(SizeX, SizeY);
				if (SizeX > 0 && SizeY > 0)
				{
					PlayerController->SetMouseLocation(SizeX / 2, SizeY / 2);
				}
				else
				{
					AstrosolLogFailure(
						TEXT("AstrosolCharacter cursor center"),
						TEXT("AAstrosolCharacter::ApplyCursorMode"),
						FString::Printf(TEXT("Viewport size was %dx%d when showing the mouse"), SizeX, SizeY));
				}
			}
		}
	}
	else
	{
		if (PlayerController->bShowMouseCursor)
		{
			// Put the hidden cursor back on the crosshair.
			int32 SizeX = 0, SizeY = 0;
			PlayerController->GetViewportSize(SizeX, SizeY);
			if (SizeX > 0 && SizeY > 0) PlayerController->SetMouseLocation(SizeX / 2, SizeY / 2);
		}
		PlayerController->bShowMouseCursor = false;
		PlayerController->SetInputMode(FInputModeGameOnly());
	}
}

void AAstrosolCharacter::SelectHotbar(int32 Index)
{
	if (!Inventory || (bDropPodControlsLocked && !bInventoryOpen))
	{
		return;
	}

	if (HasFocusedCheatStatField())
	{
		return;
	}

	if (bInventoryOpen)
	{
		if (InventoryWidget)
		{
			const int32 Hovered = InventoryWidget->GetHoveredBackpackIndex();
			if (Inventory->IsHolding())
			{
				Inventory->AssignHeldToHotbar(Index, false);
			}
			else if (Hovered != INDEX_NONE)
			{
				Inventory->AssignHotbarFromBackpack(Hovered, Index);
			}
			InventoryWidget->RefreshInventory();
		}
		RefreshOpenUi();
		return;
	}

	Inventory->SetSelectedHotbar(Index);
	RefreshOpenUi();
}

void AAstrosolCharacter::UseSelectedItem()
{
	if (AstrosolControls::IsTaken(TakenUseKey))
	{
		return;
	}
	if (bWristCursor)
	{
		if (Suit)
		{
			Suit->ClickWrist();
		}
		return;
	}
	if (bInventoryOpen || bCheatMenuOpen || bDropPodControlsLocked || !Inventory)
	{
		return;
	}

	if (AstrosolItems::IsConsumable(Inventory->GetSelectedHotbarItem()))
	{
		Inventory->UseSelectedHotbar();
		RefreshOpenUi();
		return;
	}

	if (IsFallDamageLocked())
	{
		return;
	}

	if (Mining)
	{
		Mining->SetMineHeld(true);
	}
}

void AAstrosolCharacter::UseSelectedItemReleased()
{
	if (Mining)
	{
		Mining->SetMineHeld(false);
	}
}

void AAstrosolCharacter::PlaceStarted()
{
	if (bInventoryOpen || bCheatMenuOpen || bDropPodControlsLocked || bWristCursor)
	{
		return;
	}
	if (IsFallDamageLocked())
	{
		return;
	}
	if (Mining)
	{
		Mining->SetPlaceHeld(true);
	}
}

void AAstrosolCharacter::PlaceCompleted()
{
	if (Mining)
	{
		Mining->SetPlaceHeld(false);
	}
}

void AAstrosolCharacter::HandleEscape()
{
	if (bMainMenuOpen)
	{
		return;
	}
	if (bPauseOpen)
	{
		SetPauseMenuOpen(false);
		return;
	}
	if (bInventoryOpen)
	{
		SetInventoryOpen(false);
		return;
	}
	if (bCheatMenuOpen)
	{
		SetCheatMenuOpen(false);
		return;
	}
	SetPauseMenuOpen(true);
}

void AAstrosolCharacter::Hotbar1() { SelectHotbar(0); }
void AAstrosolCharacter::Hotbar2() { SelectHotbar(1); }
void AAstrosolCharacter::Hotbar3() { SelectHotbar(2); }
void AAstrosolCharacter::Hotbar4() { SelectHotbar(3); }
void AAstrosolCharacter::Hotbar5() { SelectHotbar(4); }
void AAstrosolCharacter::Hotbar6() { SelectHotbar(5); }
void AAstrosolCharacter::Hotbar7() { SelectHotbar(6); }
void AAstrosolCharacter::Hotbar8() { SelectHotbar(7); }
void AAstrosolCharacter::Hotbar9() { SelectHotbar(8); }

void AAstrosolCharacter::MoveInput(const FInputActionValue& Value)
{
	if (bInventoryOpen || bCheatMenuOpen || bDropPodControlsLocked || IsFallDamageLocked()
		|| (DevTools && DevTools->IsFlying()))
	{
		return;
	}

	FVector2D Movement = Value.Get<FVector2D>();
	if (TakenMoveKeys.Num() == 4 && IsWristGroupActive())
	{
		// A move key the wrist group owns does not move the player.
		if ((Movement.Y > 0 && AstrosolControls::IsTaken(TakenMoveKeys[0])) || (Movement.Y < 0 && AstrosolControls::IsTaken(TakenMoveKeys[1]))) Movement.Y = 0;
		if ((Movement.X < 0 && AstrosolControls::IsTaken(TakenMoveKeys[2])) || (Movement.X > 0 && AstrosolControls::IsTaken(TakenMoveKeys[3]))) Movement.X = 0;
	}
	if (!GetController())
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter move"),
			TEXT("AAstrosolCharacter::MoveInput"),
			TEXT("Move input arrived with no controller"));
		return;
	}

	AddMovementInput(GetActorRightVector(), Movement.X);
	AddMovementInput(GetActorForwardVector(), Movement.Y);
}

void AAstrosolCharacter::LookInput(const FInputActionValue& Value)
{
	if (bInventoryOpen || bCheatMenuOpen || bDropPodLookLocked || IsFallDamageLocked() || bWristCursor)
	{
		return;
	}

	const FVector2D Look = Value.Get<FVector2D>();
	if (!GetController())
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter look"),
			TEXT("AAstrosolCharacter::LookInput"),
			TEXT("Look input arrived with no controller"));
		return;
	}

	const float Sensitivity = AstrosolGameConfig::GetMouseSensitivity();
	AddControllerYawInput(Look.X * Sensitivity);
	AddControllerPitchInput(Look.Y * Sensitivity);
	ClampLookPitch();
}

void AAstrosolCharacter::JumpStarted()
{
	if (AstrosolControls::IsTaken(TakenJumpKey))
	{
		return;
	}
	if (bDropPodControlsLocked || IsFallDamageLocked() || (DevTools && DevTools->ShouldSkipJump()))
	{
		return;
	}
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	const bool bAirborne = Movement && Movement->IsFalling();
	if (JumpJet)
	{
		JumpJet->JumpPressed(bAirborne);
	}
	Jump();
}

void AAstrosolCharacter::JumpCompleted()
{
	if (DevTools && DevTools->IsFlying())
	{
		return;
	}
	StopJumping();
	if (JumpJet)
	{
		JumpJet->JumpReleased();
	}
}

void AAstrosolCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
	if (JumpJet)
	{
		const UCharacterMovementComponent* Movement = GetCharacterMovement();
		JumpJet->NotifyAirborne(Movement && Movement->IsFalling());
	}
}

void AAstrosolCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	UAstrosolSoundBoard::PlayJump(this);
	if (Suit)
	{
		Suit->NotifyJump();
	}
}

void AAstrosolCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	bLedgeArmed = false;
	const bool bGrazed = LedgeAirSeconds >= 0.0f && LedgeAirSeconds < AstrosolLedge::GrazeSeconds;
	LedgeAirSeconds = -1.0f;
	LedgeGrazes = bGrazed ? LedgeGrazes + 1 : 0;
	if (bGrazed)
	{
		// The capsule clipped the edge on the way off. Try again a few times without a landing.
		bLedgeArmed = LedgeGrazes < 4;
		MaxFallSpeedCms = 0.0f;
		bWasAirborne = false;
		return;
	}
	UAstrosolSoundBoard::PlayLand(this);
	if (JumpJet)
	{
		JumpJet->NotifyAirborne(false);
	}

	if (bDropPodControlsLocked)
	{
		// Settling onto the ground after leaving the pod must not cut the tumble short.
		MaxFallSpeedCms = 0.0f;
		bWasAirborne = false;
		return;
	}

	if (!bSpawnHeld && !bLoggedFirstSpawnLand)
	{
		bLoggedFirstSpawnLand = true;
		AstrosolLogFailure(
			TEXT("AstrosolCharacter first spawn land"),
			TEXT("AAstrosolCharacter::Landed"),
			FString::Printf(
				TEXT("First landing after spawn hold release at Z=%.1f"),
				GetActorLocation().Z));
	}

	const float FallSpeedCms = MaxFallSpeedCms;
	MaxFallSpeedCms = 0.0f;
	bWasAirborne = false;

	if (bIgnoreSpawnLand)
	{
		bIgnoreSpawnLand = false;
		if (Suit)
		{
			Suit->NotifyLand(0.0f);
		}
		return;
	}

	if (DevTools && (DevTools->IsFlying() || DevTools->ConsumeIgnoreFallDamage()))
	{
		if (Suit)
		{
			Suit->NotifyLand(0.0f);
		}
		return;
	}

	const float ExcessSpeed = FallSpeedCms / 100.0f - AstrosolGameConfig::GetFloat(TEXT("fall_speed_threshold"), 9.0f);
	const float FallDamage = ExcessSpeed > 0.0f ? ExcessSpeed * AstrosolGameConfig::GetFloat(TEXT("fall_damage_scale"), 4.0f) : 0.0f;
	if (ExcessSpeed > 0.0f && Survival)
	{
		Survival->ApplyFallDamage(FallSpeedCms);
	}
	if (Suit)
	{
		Suit->NotifyLand(FallDamage);
	}
}
