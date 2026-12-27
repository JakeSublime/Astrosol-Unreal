#include "AstrosolCharacter.h"
#include "Astrosol.h"
#include "AstrosolCheatWidget.h"
#include "AstrosolGameConfig.h"
#include "AstrosolDevFlags.h"
#include "AstrosolFlashlightComponent.h"
#include "AstrosolHudWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolInventoryWidget.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMiningComponent.h"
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
#include "VoxelComponents/VoxelInvokerComponent.h"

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

	VoxelInvoker = CreateDefaultSubobject<UVoxelSimpleInvokerComponent>(TEXT("VoxelInvoker"));
	VoxelInvoker->SetupAttachment(GetCapsuleComponent());
	if (VoxelInvoker)
	{
		VoxelInvoker->bUseForLOD = true;
		VoxelInvoker->LODRange = 8000.f;
		VoxelInvoker->bUseForCollisions = true;
		VoxelInvoker->CollisionsRange = 4000.f;
		VoxelInvoker->bUseForNavmesh = false;
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter voxel invoker"),
			TEXT("AAstrosolCharacter::AAstrosolCharacter"),
			TEXT("Failed to create the Voxel Simple Invoker component"));
	}

	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetHiddenInGame(true);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->JumpZVelocity = 420.0f;
	GetCharacterMovement()->AirControl = 0.35f;

	Survival = CreateDefaultSubobject<UAstrosolSurvivalComponent>(TEXT("Survival"));
	Inventory = CreateDefaultSubobject<UAstrosolInventoryComponent>(TEXT("Inventory"));
	Mining = CreateDefaultSubobject<UAstrosolMiningComponent>(TEXT("Mining"));
	Flashlight = CreateDefaultSubobject<UAstrosolFlashlightComponent>(TEXT("Flashlight"));
	Suit = CreateDefaultSubobject<UAstrosolSuitComponent>(TEXT("Suit"));
	if (!Survival || !Inventory || !Mining || !Flashlight || !Suit)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter suit components"),
			TEXT("AAstrosolCharacter::AAstrosolCharacter"),
			TEXT("Failed to create survival, inventory, mining, flashlight, or suit"));
	}
}

void AAstrosolCharacter::BeginPlay()
{
	Super::BeginPlay();
	AstrosolDevFlags::Reset();
	bIgnoreSpawnLand = true;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		const float Gravity = AstrosolGameConfig::GetFloat(TEXT("gravity"), 9.8f);
		Movement->GravityScale = Gravity / 9.8f;
		Movement->JumpZVelocity = AstrosolGameConfig::GetFloat(TEXT("jump_speed"), 4.2f) * 100.0f;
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
	EnsureHud();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(UiTimer, this, &AAstrosolCharacter::RefreshOpenUi, 0.25f, true);
	}
}

void AAstrosolCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TrackFallSpeed();
	ClampLookPitch();
}

bool AAstrosolCharacter::IsFallDamageLocked() const
{
	return Suit && Suit->IsFallDamagePlaying();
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
		MaxFallSpeedCms = FMath::Max(MaxFallSpeedCms, -GetVelocity().Z);
	}
}

void AAstrosolCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UiTimer);
	}
	Super::EndPlay(EndPlayReason);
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

	const FKey CheatKey = AstrosolGameConfig::GetBind(TEXT("toggle_cheat"), EKeys::Slash);
	FInputKeyBinding& CheatKeyBind = PlayerInputComponent->BindKey(CheatKey, IE_Pressed, this, &AAstrosolCharacter::ToggleCheatMenu);
	CheatKeyBind.bConsumeInput = true;
	CheatKeyBind.bExecuteWhenPaused = true;

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInputComponent)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter input component"),
			TEXT("AAstrosolCharacter::SetupPlayerInputComponent"),
			TEXT("Player input component is not an Enhanced Input component"));
		PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("flashlight"), EKeys::F), IE_Pressed, this, &AAstrosolCharacter::ToggleFlashlight);
		PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("toggle_sunshade"), EKeys::H), IE_Pressed, this, &AAstrosolCharacter::ToggleVisor);
		PlayerInputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AAstrosolCharacter::HandleEscape);
		return;
	}

	EnhancedInputComponent->BindDebugKey(CheatKey, IE_Pressed, this, &AAstrosolCharacter::HandleCheatMenuDebugKey, true);

	if (!MoveAction || !LookAction || !JumpAction || !InventoryAction || !UseAction || !CheatAction)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCharacter input bind"),
			TEXT("AAstrosolCharacter::SetupPlayerInputComponent"),
			TEXT("Move, look, jump, inventory, use, or cheat action is missing"));
		PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("flashlight"), EKeys::F), IE_Pressed, this, &AAstrosolCharacter::ToggleFlashlight);
		PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("toggle_sunshade"), EKeys::H), IE_Pressed, this, &AAstrosolCharacter::ToggleVisor);
		PlayerInputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AAstrosolCharacter::HandleEscape);
		return;
	}

	EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AAstrosolCharacter::MoveInput);
	EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AAstrosolCharacter::LookInput);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AAstrosolCharacter::JumpStarted);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &AAstrosolCharacter::JumpCompleted);
	EnhancedInputComponent->BindAction(InventoryAction, ETriggerEvent::Started, this, &AAstrosolCharacter::ToggleInventory);
	EnhancedInputComponent->BindAction(UseAction, ETriggerEvent::Started, this, &AAstrosolCharacter::UseSelectedItem);
	EnhancedInputComponent->BindAction(UseAction, ETriggerEvent::Completed, this, &AAstrosolCharacter::UseSelectedItemReleased);
	EnhancedInputComponent->BindAction(CheatAction, ETriggerEvent::Started, this, &AAstrosolCharacter::ToggleCheatMenu);

	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("flashlight"), EKeys::F), IE_Pressed, this, &AAstrosolCharacter::ToggleFlashlight);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("toggle_sunshade"), EKeys::H), IE_Pressed, this, &AAstrosolCharacter::ToggleVisor);
	PlayerInputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AAstrosolCharacter::HandleEscape);
	const FKey PlaceKey = AstrosolGameConfig::GetBind(TEXT("place"), EKeys::RightMouseButton);
	PlayerInputComponent->BindKey(PlaceKey, IE_Pressed, this, &AAstrosolCharacter::PlaceStarted);
	PlayerInputComponent->BindKey(PlaceKey, IE_Released, this, &AAstrosolCharacter::PlaceCompleted);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_1"), EKeys::One), IE_Pressed, this, &AAstrosolCharacter::Hotbar1);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_2"), EKeys::Two), IE_Pressed, this, &AAstrosolCharacter::Hotbar2);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_3"), EKeys::Three), IE_Pressed, this, &AAstrosolCharacter::Hotbar3);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_4"), EKeys::Four), IE_Pressed, this, &AAstrosolCharacter::Hotbar4);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_5"), EKeys::Five), IE_Pressed, this, &AAstrosolCharacter::Hotbar5);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_6"), EKeys::Six), IE_Pressed, this, &AAstrosolCharacter::Hotbar6);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_7"), EKeys::Seven), IE_Pressed, this, &AAstrosolCharacter::Hotbar7);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_8"), EKeys::Eight), IE_Pressed, this, &AAstrosolCharacter::Hotbar8);
	PlayerInputComponent->BindKey(AstrosolGameConfig::GetBind(TEXT("slot_9"), EKeys::Nine), IE_Pressed, this, &AAstrosolCharacter::Hotbar9);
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
	SetInventoryOpen(!bInventoryOpen);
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

	bInventoryOpen = bOpen;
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
		InventoryWidget->RefreshInventory();
	}
	else
	{
		InventoryWidget->RemoveFromParent();
	}
	ApplyCursorMode();
}

void AAstrosolCharacter::CloseInventory()
{
	SetInventoryOpen(false);
}

void AAstrosolCharacter::ToggleCheatMenu()
{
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
	if (Key != AstrosolGameConfig::GetBind(TEXT("toggle_cheat"), EKeys::Slash))
	{
		return;
	}
	ToggleCheatMenu();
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
	if (Mining)
	{
		Mining->StopMiningInput();
	}
	Suit->TryToggleVisor();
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
		HudWidget->SetVisibility(bInventoryOpen ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible);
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

	if (bInventoryOpen || bCheatMenuOpen)
	{
		const bool bCursorWasHidden = !PlayerController->bShowMouseCursor;
		PlayerController->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PlayerController->SetInputMode(InputMode);

		if (bCursorWasHidden)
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
	else
	{
		PlayerController->bShowMouseCursor = false;
		PlayerController->SetInputMode(FInputModeGameOnly());
	}
}

void AAstrosolCharacter::SelectHotbar(int32 Index)
{
	if (!Inventory)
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
			if (Hovered != INDEX_NONE)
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
	if (bInventoryOpen || bCheatMenuOpen || !Inventory)
	{
		return;
	}

	if (AstrosolItems::IsConsumable(Inventory->GetSelectedHotbarItem()))
	{
		Inventory->UseSelectedHotbar();
		RefreshOpenUi();
		return;
	}

	if (Suit && Suit->IsVisorBusy())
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
	if (bInventoryOpen || bCheatMenuOpen)
	{
		return;
	}
	if (Suit && Suit->IsVisorBusy())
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
	if (bInventoryOpen)
	{
		SetInventoryOpen(false);
		return;
	}
	if (bCheatMenuOpen)
	{
		SetCheatMenuOpen(false);
	}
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
	if (bInventoryOpen || bCheatMenuOpen || IsFallDamageLocked())
	{
		return;
	}

	const FVector2D Movement = Value.Get<FVector2D>();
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
	if (bInventoryOpen || bCheatMenuOpen || IsFallDamageLocked())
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
	if (IsFallDamageLocked())
	{
		return;
	}
	Jump();
}

void AAstrosolCharacter::JumpCompleted()
{
	StopJumping();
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
	UAstrosolSoundBoard::PlayLand(this);

	const float FallSpeedCms = MaxFallSpeedCms;
	MaxFallSpeedCms = 0.0f;
	bWasAirborne = false;

	if (bIgnoreSpawnLand)
	{
		bIgnoreSpawnLand = false;
		if (Suit)
		{
			Suit->NotifyLand(false);
		}
		return;
	}

	const bool bFallDamage = FallSpeedCms > AstrosolGameConfig::GetFloat(TEXT("fall_speed_threshold"), 9.0f) * 100.0f;
	if (bFallDamage && Survival)
	{
		Survival->ApplyFallDamage(FallSpeedCms);
	}
	if (Suit)
	{
		Suit->NotifyLand(bFallDamage);
	}
}
