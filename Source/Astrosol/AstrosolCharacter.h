#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "AstrosolCharacter.generated.h"

class UAstrosolCheatWidget;
class UAstrosolContainerComponent;
class UAstrosolFlashlightComponent;
class UAstrosolHudWidget;
class UAstrosolInventoryComponent;
class UAstrosolInventoryWidget;
class UAstrosolJumpJetComponent;
class UAstrosolPauseWidget;
class UAstrosolMainMenuWidget;
class UAstrosolMiningComponent;
class UAstrosolSuitComponent;
class UAstrosolSurvivalComponent;
class UAstrosolDevToolsComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class AVoxelWorld;
class AAstrosolDropPod;
class AAstrosolMachine;
class UAstrosolMoonInvokerComponent;
struct FInputActionValue;

/**
 * First-person pawn: WASD moves, mouse looks, Space jumps.
 * Survival, crafting, and HUD refresh run on short timers.
 */
UCLASS()
class ASTROSOL_API AAstrosolCharacter : public ACharacter
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Voxel", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolMoonInvokerComponent> VoxelInvoker;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Voxel", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolMoonInvokerComponent> NearVoxelInvoker;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolSurvivalComponent> Survival;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolInventoryComponent> Inventory;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolMiningComponent> Mining;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolFlashlightComponent> Flashlight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolSuitComponent> Suit;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolJumpJetComponent> JumpJet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Astrosol", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAstrosolDevToolsComponent> DevTools;

	UPROPERTY()
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY()
	TObjectPtr<UInputAction> InventoryAction;

	UPROPERTY()
	TObjectPtr<UInputAction> UseAction;

	UPROPERTY()
	TObjectPtr<UInputAction> CheatAction;

	UPROPERTY()
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY()
	TObjectPtr<UAstrosolHudWidget> HudWidget;

	UPROPERTY()
	TObjectPtr<UAstrosolInventoryWidget> InventoryWidget;

	UPROPERTY()
	TObjectPtr<UAstrosolCheatWidget> CheatWidget;

	UPROPERTY()
	TObjectPtr<UAstrosolPauseWidget> PauseWidget;

	UPROPERTY()
	TObjectPtr<UAstrosolMainMenuWidget> MainMenuWidget;

public:
	AAstrosolCharacter();

	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
	UAstrosolSurvivalComponent* GetSurvival() const { return Survival; }
	UAstrosolInventoryComponent* GetInventory() const { return Inventory; }
	UAstrosolMiningComponent* GetMining() const { return Mining; }
	UAstrosolFlashlightComponent* GetFlashlight() const { return Flashlight; }
	UAstrosolSuitComponent* GetSuit() const { return Suit; }
	UAstrosolHudWidget* GetHudWidget() const { return HudWidget; }
	UAstrosolJumpJetComponent* GetJumpJet() const { return JumpJet; }
	UAstrosolDevToolsComponent* GetDevTools() const { return DevTools; }
	/** False while spawn hold, the drop pod, or a fall reaction has the controls. */
	bool CanUseJumpJet() const;
	bool IsSpawnHeld() const { return bSpawnHeld; }
	/** True while the player is sprinting and actually moving on the ground. */
	bool IsSprinting() const;
	/** True while the raised wrist display owns the mouse cursor. */
	bool IsWristCursorActive() const { return bWristCursor; }
	/** Frees the cursor for the wrist display, or gives the mouse back to look. */
	void SetWristCursor(bool bActive);
	/** Called by the suit as the wrist display comes up or goes down. */
	void SetWristRaised(bool bRaised);
	bool IsPauseMenuOpen() const { return bPauseOpen; }
	void SetPauseMenuOpen(bool bOpen);
	bool IsMainMenuOpen() const { return bMainMenuOpen; }
	void StartNewGame();
	void LoadSavedGame();
	AAstrosolDropPod* GetDropPod() const { return DropPod.Get(); }
	AVoxelWorld* GetVoxelWorld() const { return FindVoxelWorld(); }
	bool IsInventoryOpen() const { return bInventoryOpen; }
	void CloseInventory();
	/** Opens the backpack beside a container. */
	void OpenContainer(UAstrosolContainerComponent* Container);
	/** Opens the backpack beside a placed machine. */
	void OpenMachine(AAstrosolMachine* Machine);
	bool IsFallDamageLocked() const;
	bool IsCheatMenuOpen() const { return bCheatMenuOpen; }
	bool HasFocusedCheatStatField() const;

	/** True from the start of the drop pod opening until the player is back on their feet. */
	bool IsInDropPod() const { return bDropPodControlsLocked; }
	void SetDropPodLookLocked(bool bLocked) { bDropPodLookLocked = bLocked; }
	/** Keeps look within HalfArcDeg to either side of CenterYaw while seated in the drop pod. */
	void LimitDropPodLook(float CenterYaw, float HalfArcDeg);
	/** Starts the tumble while the pod still carries the player out of the doorway. */
	void StartDropPodTumble(float SecondsToGround);
	/** Puts the player on the ground outside the pod and finishes the tumble without damage. */
	void TumbleOutOfDropPod(const FVector& Location, const FRotator& Facing);
	void UnlockDropPodControls();
	/** Puts a loaded on-foot player back on their feet and holds them until ground collision exists there. */
	void RestoreLoadedOnFoot();

protected:
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void OnJumped_Implementation() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	void LogSpawnViewIfUnexpected();
	void BeginSpawnHold();
	void TickWorldStream();
	void ReleaseSpawnHold();
	// PROTECTED FIX: spawn hold waits only for collision. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// See AstrosolCharacter.cpp.
	bool GroundCollisionReady();
	void LogFirstVoxelMeshIfNeeded();
	void LogSpawnHoldTimeoutIfNeeded();
	void RefreshPlayInvokersAfterWorldCreated();
	bool PlayerIsUnderground() const;
	void UpdateTunnelLookAhead();
	AVoxelWorld* FindVoxelWorld() const;
	void PrepareDropPod();
	void ShowMainMenu();
	void HideMainMenu();
	void BeginLoadedRun();
	void FinishLoadedRun();
	void FreeDropPodLook();
	void StartDropPod();
	void EjectPressed();
	void InteractPressed();
	void EjectOrInteractPressed();

	void EnsureRuntimeInput();
	void AddDefaultMappingContext();
	void EnsureHud();
	void RefreshOpenUi();
	void ToggleInventory();
	void SetInventoryOpen(bool bOpen);
	void ToggleCheatMenu();
	void HandleCheatMenuDebugKey(FKey Key, FInputActionValue Value);
	void SetCheatMenuOpen(bool bOpen);
	void ToggleFlashlight();
	void ToggleJumpJet();
	void ToggleVisor();
	void WristPressed();
	void WristReleased();
	void ApplyCursorMode();
	void ClampLookPitch();
	void TrackFallSpeed();
	void CheckLedgeLaunch(float DeltaSeconds);
	void ApplyWalkSlope();
	// PROTECTED FIX: uphill slowdown direction. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// See AstrosolCharacter.cpp.
	void ApplyUphillWalkSpeed();
	void TickLadder();
	void UpdatePickupPrompt();
	void SprintPressed();
	void SprintReleased();
	void RefreshSprintHeld();
	bool SprintControlsAvailable() const;
	bool SprintKeyDown() const;
	bool WantsSprintSpeed() const;
	bool HasForwardSprintInput() const;
	void SelectHotbar(int32 Index);

	void MoveInput(const FInputActionValue& Value);
	void LookInput(const FInputActionValue& Value);
	void JumpStarted();
	void JumpCompleted();
	void UseSelectedItem();
	void UseSelectedItemReleased();
	void PlaceStarted();
	void PlaceCompleted();
	void HandleEscape();
	void BindPlayKey(UInputComponent* Input, const FKey& Key, void (AAstrosolCharacter::*Handler)());
	void BindGroupedKeys(UInputComponent* Input);
	bool IsWristGroupActive() const;
	void ToggleWristCursor();
	void WristNextPage();
	void WristPreviousPage();
	void StepHotbar(int32 Step);
	void HotbarNext();
	void HotbarPrevious();
	void StartUiCapture();
	void Hotbar1();
	void Hotbar2();
	void Hotbar3();
	void Hotbar4();
	void Hotbar5();
	void Hotbar6();
	void Hotbar7();
	void Hotbar8();
	void Hotbar9();

private:
	TWeakObjectPtr<AAstrosolDropPod> DropPod;
	bool bDropPodPending = false;
	bool bDropPodControlsLocked = false;
	bool bDropPodLookLocked = false;
	bool bInventoryOpen = false;
	bool bWristCursor = false;
	bool bWristCursorWanted = false;
	bool bPauseOpen = false;
	bool bMainMenuOpen = false;
	bool bLoadPending = false;
	bool bLoadedRun = false;
	bool bLoadGroundHold = false;
	bool bPickupPromptShown = false;
	FKey PauseKey;
	FKey TakenJumpKey;
	FKey TakenUseKey;
	FKey TakenInventoryKey;
	TArray<FKey> TakenMoveKeys;
	bool bCheatMenuOpen = false;
	bool bIgnoreSpawnLand = true;
	bool bWasAirborne = false;
	float MaxFallSpeedCms = 0.0f;
	uint64 LastCheatToggleFrame = 0;
	FTimerHandle UiTimer;
	FTimerHandle StreamTimer;
	bool bSpawnHeld = true;
	bool bLastSpawnHold = true;
	bool bLastUnderground = false;
	bool bRefreshedInvokersAfterWorldCreate = false;
	bool bLoggedSpawnHoldTimeout = false;
	bool bLoggedFirstVoxelMesh = false;
	bool bLoggedFirstSpawnLand = false;
	float SpawnHoldStartSeconds = -1.0f;
	float VoxelWorldCreatedSeconds = -1.0f;
	float SavedGravityScale = 1.0f;
	float WalkableFloorAngleDeg = 60.0f;
	float UphillSlowFraction = 0.25f;
	float BaseWalkSpeedCms = 0.0f;
	bool bSprintHeld = false;
	float SprintSpeedMultiplier = 1.5f;
	float SprintMaxAngleDeg = 50.0f;
	FKey SprintKey;
	float LedgeDropSpeedShare = 0.25f;
	float LedgeMinDropCm = 100.0f;
	float LedgeCarriedZ = 0.0f;
	float LedgeAirSeconds = -1.0f;
	double LedgeLastZ = 0.0;
	bool bLedgeArmed = true;
	bool bLedgeHasLastZ = false;
	int32 LedgeGrazes = 0;
	TWeakObjectPtr<AVoxelWorld> CachedVoxelWorld;
	TArray<TWeakObjectPtr<AActor>> LookAheadActors;
};
