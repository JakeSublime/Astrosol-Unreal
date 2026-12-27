#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AstrosolCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UVoxelSimpleInvokerComponent;
struct FInputActionValue;

/**
 * First-person pawn: WASD moves, mouse looks, Space jumps.
 * Uses Unreal's default character tick. No extra per-frame work.
 */
UCLASS()
class ASTROSOL_API AAstrosolCharacter : public ACharacter
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Voxel", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UVoxelSimpleInvokerComponent> VoxelInvoker;

	UPROPERTY()
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY()
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

public:
	AAstrosolCharacter();

	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }

protected:
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void LogSpawnViewIfUnexpected();

	void EnsureRuntimeInput();
	void AddDefaultMappingContext();

	void MoveInput(const FInputActionValue& Value);
	void LookInput(const FInputActionValue& Value);
	void JumpStarted();
	void JumpCompleted();
};
