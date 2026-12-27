#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "AstrosolCharacter.generated.h"

class UAstrosolCheatWidget;
class UAstrosolFlashlightComponent;
class UAstrosolHudWidget;
class UAstrosolInventoryComponent;
class UAstrosolInventoryWidget;
class UAstrosolMiningComponent;
class UAstrosolSuitComponent;
class UAstrosolSurvivalComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UVoxelSimpleInvokerComponent;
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
	TObjectPtr<UVoxelSimpleInvokerComponent> VoxelInvoker;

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

public:
	AAstrosolCharacter();

	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
	UAstrosolSurvivalComponent* GetSurvival() const { return Survival; }
	UAstrosolInventoryComponent* GetInventory() const { return Inventory; }
	UAstrosolMiningComponent* GetMining() const { return Mining; }
	UAstrosolFlashlightComponent* GetFlashlight() const { return Flashlight; }
	UAstrosolSuitComponent* GetSuit() const { return Suit; }
	bool IsInventoryOpen() const { return bInventoryOpen; }
	void CloseInventory();
	bool IsFallDamageLocked() const;
	bool IsCheatMenuOpen() const { return bCheatMenuOpen; }
	bool HasFocusedCheatStatField() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void OnJumped_Implementation() override;
	virtual void Landed(const FHitResult& Hit) override;

	void LogSpawnViewIfUnexpected();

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
	void ToggleVisor();
	void ApplyCursorMode();
	void ClampLookPitch();
	void TrackFallSpeed();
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
	bool bInventoryOpen = false;
	bool bCheatMenuOpen = false;
	bool bIgnoreSpawnLand = true;
	bool bWasAirborne = false;
	float MaxFallSpeedCms = 0.0f;
	uint64 LastCheatToggleFrame = 0;
	FTimerHandle UiTimer;
};
