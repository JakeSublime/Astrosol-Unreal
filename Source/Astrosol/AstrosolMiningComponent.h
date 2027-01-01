#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMeteorField.h"
#include "AstrosolRockField.h"
#include "VoxelIntBox.h"
#include "AstrosolMiningComponent.generated.h"

class AAstrosolCableRun;
class AAstrosolCharacter;
class AVoxelWorld;
class UAstrosolConverterBeam;
class UAstrosolHudWidget;
class UCameraComponent;
class UMaterialInterface;
class UProceduralMeshComponent;
class USceneComponent;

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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetMineHeld(bool bHeld);
	void SetPlaceHeld(bool bHeld);
	void StopMiningInput();

	/** Terrain piece key of the solid ground at WorldPoint, a point on the surface. None when nothing is there. */
	FName TerrainKeyAt(const FVector& WorldPoint, const FVector& Normal) const;
	/** What the crosshair is on, for the debug overlay. Empty when nothing. */
	FString DescribeAim() const;
	const FAstrosolMeteorTarget& GetAimedMeteor() const { return AimedMeteor; }

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> ConverterRoot;

	UPROPERTY()
	TObjectPtr<USceneComponent> Muzzle;

	UPROPERTY()
	TObjectPtr<UAstrosolConverterBeam> Beam;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> FaceMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FaceMaterial;

	UPROPERTY()
	TObjectPtr<AVoxelWorld> VoxelWorld;

	bool bBeamTried = false;
	bool bMineHeld = false;
	bool bPlaceHeld = false;
	bool bHasAim = false;
	bool bAimingRock = false;
	bool bAimingCube = false;
	bool bAimingMeteor = false;
	bool bCablePending = false;
	FVector PendingCablePoint = FVector::ZeroVector;
	TWeakObjectPtr<AAstrosolCableRun> PendingCableTack;
	void ClearCablePending();
	void ShowCableTack(const FVector& AtCm);
	bool bConverterVisible = false;
	bool bLoggedBedrockRefuse = false;
	bool bLoggedOpenRefuse = false;
	bool bLoggedAimMiss = false;
	bool bLoggedBuriedRockRefuse = false;
	bool bLoggedRockBackpackRefuse = false;
	bool bLoggedRockEnergyRefuse = false;
	bool bLoggedRockBreakRefuse = false;
	bool bAppliedVoxelPlaySettings = false;
	bool bLoggedLateMineRemesh = false;
	bool bLodFrozenForMineRemesh = false;
	int32 PendingMineRemeshHolds = 0;
	float MineProgress = 0.0f;
	float InstantMineGapWait = 0.0f;
	mutable EAstrosolItemId CachedRockDrop = EAstrosolItemId::None;
	float PlaceWait = 0.0f;
	float PlaceBeamUntil = 0.0f;
	FVector AimPoint = FVector::ZeroVector;
	FVector AimNormal = FVector::UpVector;
	FIntVector AimVoxel = FIntVector::ZeroValue;
	EAstrosolItemId AimMaterial = EAstrosolItemId::None;
	FAstrosolRockInfo AimedRock;
	TWeakObjectPtr<class AAstrosolBuildCube> AimedCube;
	FAstrosolMeteorTarget AimedMeteor;
	// The target MineProgress belongs to.
	FIntVector MinedVoxel = FIntVector::ZeroValue;
	int32 MinedRockId = INDEX_NONE;
	bool bMinedRock = false;
	FAstrosolMeteorTarget MinedMeteor;
	bool bLastHudBuriedHint = false;
	int32 LastHudBuriedUncoveredPct = -1;
	int32 LastHudBuriedNeededPct = -1;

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
	/** Share of the current mine that is done, 0..1. */
	float MineProgress01() const;
	void AdvanceRockMine(float DeltaTime);
	bool FinishRockMine();
	void TryPlace();
	bool FinishMine();
	void CompleteMineBreak(FIntVector AimedVoxel, EAstrosolItemId YieldId, float Cost, FVoxelIntBox EditedBounds);
	bool FinishPlace();
	void DrawBeam(bool bTake);
	void HideBeam();
	void DrawFaceOutline();
	void HideFaceOutline();
	bool ConverterCanEdit() const;
	bool SelectedConsumableBlocksMining() const;
	EAstrosolItemId CurrentMineMaterial() const;
	EAstrosolItemId RockDropItem() const;
	float ConverterScale() const;
	float InstantMineGapSeconds() const;
	int32 MaterialIndexAt(const FIntVector& Voxel) const;
	int32 CurrentMineMaterialIndex() const;
	bool AimedVoxelIsBedrock() const;
	bool EditSphereTouchesBedrock(const FVector& WorldCenter) const;
	bool AimedVoxelIsOpen(const FIntVector& Voxel, float& OutDensity) const;
	bool AimedVoxelIsSolid(const FIntVector& Voxel) const;
	bool ResolveAimedSolidVoxel(const FVector& HitPoint, const FVector& LookDir, FIntVector& OutVoxel) const;
	FVector MineEditCenter() const;
	void ApplyVoxelPlaySettings();
	// PROTECTED FIX: mining fixes. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// The functions below hold long-fought fixes for mining. Read their PROTECTED FIX comments
	// in AstrosolMiningComponent.cpp before changing or removing them.
	void TrimSurroundedMineSpikes(FVoxelIntBox& EditedBounds, const FIntVector& AimedVoxel);
	FVoxelIntBox MineRemeshBounds(const FVoxelIntBox& EditedBounds, const FIntVector& AimedVoxel) const;
	void RequestMineRemesh(const FVoxelIntBox& EditedBounds, const FIntVector& AimedVoxel);
	void HoldStreamingForMineRemesh();
	void ResumeStreamingAfterMineRemesh();
	void UpdateConverterLoopSound();
	void NotifyTerrainEditedAt(const FVector& WorldPoint);
	void PushMineHud();
	void ClearMineHud();
	UAstrosolHudWidget* HudWidget() const;
};
