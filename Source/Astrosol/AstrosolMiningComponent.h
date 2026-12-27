#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMiningComponent.generated.h"

class AAstrosolCharacter;
class AVoxelWorld;
class UCameraComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Matter converter mining and placing.
 * Aim, hold progress, and the beam stay on the frame because the aimed cell
 * has to be known this frame. Converter arm aim and nozzle aim run after the
 * suit pose so the arm and nozzle match look this frame. Voxel edits run only
 * when a break or place lands.
 */
UCLASS(ClassGroup = (Astrosol), meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolMiningComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolMiningComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetMineHeld(bool bHeld);
	void SetPlaceHeld(bool bHeld);
	void StopMiningInput();

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> ConverterRoot;

	UPROPERTY()
	TObjectPtr<USceneComponent> Muzzle;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BeamGlowCylinder;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BeamCoreCylinder;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> FaceMesh;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BeamPulses;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BeamMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FaceMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PulseMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BeamGlowMid;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BeamCoreMid;

	UPROPERTY()
	TObjectPtr<AVoxelWorld> VoxelWorld;

	bool bMineHeld = false;
	bool bPlaceHeld = false;
	bool bHasAim = false;
	bool bConverterVisible = false;
	float MineProgress = 0.0f;
	float PlaceWait = 0.0f;
	float PlaceBeamUntil = 0.0f;
	FVector AimPoint = FVector::ZeroVector;
	FVector AimNormal = FVector::UpVector;
	FIntVector AimVoxel = FIntVector::ZeroValue;
	EAstrosolItemId AimMaterial = EAstrosolItemId::None;

	AAstrosolCharacter* Character() const;
	void EnsureConverter();
	void EnsureBeam();
	void CacheVoxelWorld();
	void UpdateAim();
	void UpdateConverterVisibility();
	void KeepConverterOnSocketIdentity();
	void AimHeldArmAtCrosshair(float DeltaTime);
	FVector CrosshairPoint() const;
	void AdvanceMine(float DeltaTime);
	void TryPlace();
	bool FinishMine();
	bool FinishPlace();
	void DrawBeam(bool bTake);
	void HideBeam();
	void DrawFaceOutline();
	void HideFaceOutline();
	bool ConverterCanEdit() const;
	bool SelectedConsumableBlocksMining() const;
	EAstrosolItemId CurrentMineMaterial() const;
	void UpdateConverterLoopSound();
};
