#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "AstrosolDevTools.generated.h"

class AAstrosolCharacter;
class AAstrosolSkyRig;
class AVoxelWorld;
class FAstrosolTerrainCoverage;

/**
 * Cheat menu actions on the player and the world: fly, noclip, teleport, sky time,
 * chunk borders, the info overlay, and hiding the HUD or helmet.
 * Ticks only while flying. Everything else runs on a 0.25 second timer while it is on.
 */
UCLASS()
class ASTROSOL_API UAstrosolDevToolsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolDevToolsComponent();
	virtual ~UAstrosolDevToolsComponent() override;

	static UAstrosolDevToolsComponent* Get(const AActor* Owner);

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Last result worth showing in the menu, such as why a teleport was refused. */
	const FString& GetStatus() const { return Status; }

	bool IsFlying() const { return bFlying; }
	void SetFlying(bool bOn);
	/** Noclip turns flying on. Turning flying off also ends noclip. */
	bool IsNoclip() const { return bNoclip; }
	void SetNoclip(bool bOn);
	float GetFlySpeed() const { return FlySpeed; }
	float GetMinFlySpeed() const { return MinFlySpeed; }
	float GetMaxFlySpeed() const { return MaxFlySpeed; }
	void SetFlySpeed(float MetersPerSecond);

	/** Clock hours, 0 to 24. 6 is sunrise and 18 is sunset. */
	float GetClockHours() const;
	void SetClockHours(float Hours);
	FString GetClockText() const;
	float GetSkySpeed() const;
	void SetSkySpeed(float Multiplier);

	/** World position in meters. */
	FVector GetPositionMeters() const;
	bool TeleportTo(const FVector& Meters);
	bool TeleportToDropPod();
	bool TeleportToSurface();
	void SaveSpot();
	bool HasSavedSpot() const { return bHasSavedSpot; }
	bool ReturnToSavedSpot();

	int32 GetWorldSeed() const;
	void CopyWorldSeed();

	bool IsChunkGridShown() const { return bChunkGrid; }
	void SetChunkGridShown(bool bOn);
	bool IsInfoShown() const { return bInfo; }
	void SetInfoShown(bool bOn);
	bool IsHudHidden() const { return bHudHidden; }
	void SetHudHidden(bool bOn);
	bool IsHelmetHidden() const;
	void SetHelmetHidden(bool bOn);
	float GetGameSpeed() const;
	void SetGameSpeed(float Multiplier);
	void ClearFootprints();

	/** True while fly is on, so jump, ledge launch, and fall damage stay off. */
	bool ShouldSkipJump() const { return bFlying || bHoldForGround; }
	bool ShouldSkipLedgeLaunch() const { return bFlying; }
	/** First landing after fly or a teleport deals no fall damage. */
	bool ConsumeIgnoreFallDamage();
	void DisableEngineWireframeBind();

private:
	mutable FString Status;
	bool bFlying = false;
	bool bNoclip = false;
	bool bHasSavedSpot = false;
	bool bChunkGrid = false;
	bool bInfo = false;
	bool bHudHidden = false;
	bool bHoldForGround = false;
	bool bHoldForUnstick = false;
	bool bIgnoreNextFallDamage = false;
	bool bJetWasOn = false;
	bool bTimerRunning = false;
	float FlySpeed = 8.0f;
	float MinFlySpeed = 2.0f;
	float MaxFlySpeed = 100.0f;
	float FlyBoost = 2.5f;
	float SavedGravityScale = 1.0f;
	float SavedMaxFlySpeed = 600.0f;
	float SavedBrakingFlying = 0.0f;
	float HoldStartSeconds = -1.0f;
	float HoldTimeoutSeconds = 8.0f;
	float ChunkGridRangeM = 100.0f;
	int32 ChunkGridMaxBoxes = 256;
	float TimerSeconds = 0.25f;
	FVector SavedSpot = FVector::ZeroVector;
	ECollisionEnabled::Type SavedCollision = ECollisionEnabled::QueryAndPhysics;
	FTimerHandle RefreshTimer;
	TSharedPtr<FAstrosolTerrainCoverage> Coverage;

	AAstrosolCharacter* Character() const;
	AAstrosolSkyRig* FindSky() const;
	AVoxelWorld* FindVoxelWorld() const;
	void ReadConfig();
	void RefreshTimerState();
	void OnRefreshTimer();
	bool CanUseCheats(const TCHAR* Action) const;
	bool MenuBlocksFlyInput() const;
	void ApplyFlyMovement();
	void RestoreWalkMovement();
	void TickFly(float DeltaTime);
	void BeginGroundHold(const TCHAR* Why);
	void TickGroundHold();
	void FinishGroundHold(bool bTimedOut);
	bool VoxelGroundReady() const;
	bool CapsuleStuckInTerrain() const;
	bool TryUnstickFromTerrain();
	void RefreshStreaming();
	bool PlacePlayer(const FVector& WorldCm, const TCHAR* Why);
	void DrawChunkGrid();
	void PushInfoOverlay();
	void ClearInfoOverlay();
	FString MovementStateText() const;
};
