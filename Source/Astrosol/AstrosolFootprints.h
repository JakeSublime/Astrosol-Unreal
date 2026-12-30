#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolFootprints.generated.h"

class AActor;
class ACharacter;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;

/** One boot print left in the regolith. */
USTRUCT()
struct FAstrosolFootprint
{
	GENERATED_BODY()

	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	bool bLeft = false;
	double PlacedSeconds = 0.0;
	float ShownOpacity = -1.0f;

	/** Only set while the print is near the player. */
	UPROPERTY()
	TObjectPtr<UDecalComponent> Decal;
};

/**
 * Boot prints on soft ground. Prints are placed on footstep and landing events.
 * Fading, distance culling, and cleanup run on a 0.25 second timer.
 */
UCLASS()
class ASTROSOL_API UAstrosolFootprintSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAstrosolFootprintSubsystem* Get(const UObject* WorldContext);

	/** One foot landed. FootLocation is the world position of that boot. */
	void PlaceStep(const ACharacter* Walker, const FVector& FootLocation, bool bLeft);
	/** Removes prints on ground that was dug or placed. */
	void NotifyTerrainEdited(const FVector& WorldPoint);
	void ClearAll();
	int32 Num() const { return Prints.Num(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	UPROPERTY()
	TArray<FAstrosolFootprint> Prints;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PrintMaterial;

	UPROPERTY()
	TObjectPtr<AActor> Host;

	UPROPERTY()
	TObjectPtr<USceneComponent> HostRoot;

	UPROPERTY()
	TArray<TObjectPtr<UDecalComponent>> FreeDecals;

	FTimerHandle RefreshTimer;

	bool bEnabled = true;
	bool bLoggedMissingMaterial = false;
	bool bLoggedMissingMining = false;
	float LifetimeDays = 1.0f;
	float CrispShare = 0.75f;
	int32 MaxCount = 1200;
	float ShowRangeCm = 6000.0f;
	float RefreshSeconds = 0.25f;
	int32 CreatePerRefresh = 24;
	float EditClearCm = 150.0f;
	float WidthCm = 14.0f;
	float LengthCm = 32.0f;
	float DepthCm = 8.0f;
	float MinSpacingCm = 10.0f;
	float TraceUpCm = 20.0f;
	float TraceDownCm = 50.0f;
	TArray<FName> AllowedKeys;

	bool bHasLastLeft = false;
	bool bHasLastRight = false;
	FVector LastLeft = FVector::ZeroVector;
	FVector LastRight = FVector::ZeroVector;

	void LoadSettings();
	void EnsureHost();
	void EnsureMaterial();
	void StopReceivingDecals();
	void StartTimer();
	void StopTimer();
	void RefreshPrints();
	void RecycleDecal(FAstrosolFootprint& Print);
	UDecalComponent* TakeDecal();
	void ShowPrint(FAstrosolFootprint& Print, float Opacity);
	void ApplyOpacity(FAstrosolFootprint& Print, float Opacity);
	float LifetimeSeconds() const;
	float OpacityForAge(double AgeSeconds) const;
	FVector ViewerLocation() const;
	bool MaterialAllowed(FName Key) const;
	void RemovePrintAt(int32 Index);
};
