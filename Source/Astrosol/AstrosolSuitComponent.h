#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolSuitComponent.generated.h"

class AAstrosolCharacter;
class UAnimSequence;
class UAstrosolSuitAnimInstance;
class UCameraComponent;
class UMaterialInterface;
class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * Worn suit and helmet. Camera follow, helmet lag, visor, suit pose, cracks,
 * leak clip, converter arm aim, and the helmet lamp mount stay on the frame so
 * they match look this frame. Oxygen drain and the gas-leak loop stay on the
 * survival timer.
 */
UCLASS(ClassGroup = (Astrosol), meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolSuitComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolSuitComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	bool IsReady() const { return bReady; }
	bool IsFallDamagePlaying() const;
	bool IsVisorBusy() const { return bVisorBusy; }
	USkeletalMeshComponent* GetBodyMesh() const { return BodyMesh; }
	bool GetSocketTransform(FName SocketName, FTransform& OutTransform) const;
	USkeletalMeshComponent* FindSocketMesh(FName SocketName) const;

	void NotifyJump();
	void NotifyLand(bool bFallDamage);
	void TryToggleVisor();
	void UpdateLeakLoopFromSurvival();
	void SnapHelmetLag();
	void AdoptHardLandLook();
	void ApplyConverterArmAim(float DeltaTime, const FVector& AimPoint, const FVector& MuzzleLocal, bool bAimValid);

private:
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> BodyMesh;

	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> WornMeshes;

	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> LeakMeshes;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> CrackLightMesh;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> CrackHeavyMesh;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> VisorShadeMesh;

	UPROPERTY()
	TObjectPtr<UAnimSequence> JumpClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> FloatClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> LandClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> FallDamageClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> JogForwardClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> JogBackClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> HoldToolClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> VisorDownClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> VisorUpClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> OxygenLeakClip;

	bool bReady = false;
	bool bJumpLatched = false;
	bool bLandLatched = false;
	bool bLandFallDamage = false;
	bool bVisorDown = false;
	bool bVisorBusy = false;
	bool bLeakActive = false;
	bool bHelmetLagReady = false;
	bool bHardLandLookPending = false;
	float BodyTime = 0.0f;
	float VisorTime = 0.0f;
	float HelmetYaw = 0.0f;
	float HelmetPitch = 0.0f;
	UAnimSequence* CurrentBodyClip = nullptr;
	bool bCurrentBodyLoop = true;

	AAstrosolCharacter* Character() const;
	void LoadSuit();
	USkeletalMeshComponent* AddSuitMesh(const TCHAR* MeshPath, const TCHAR* ComponentName, bool bHideFromCamera, bool bLeader);
	UAnimSequence* LoadClip(const TCHAR* Path, const TCHAR* ClipName);
	void ConfigureShadows(USkeletalMeshComponent* Mesh, bool bHiddenFromCamera);
	void ApplyVisorSeeThrough();
	void ApplyCrackSeeThrough(
		USkeletalMeshComponent* Mesh,
		const TCHAR* MaterialPath,
		const TCHAR* CrackName);
	void ApplyHelmetFloorTwoSided();
	void UpdateLocomotion(float DeltaTime);
	void PlayBodyClip(UAnimSequence* Clip, bool bLoop);
	void AdvanceClipTime(float DeltaTime);
	void UpdateVisor(float DeltaTime);
	void UpdateIntegrityView();
	void UpdateHelmetLag(float DeltaTime);
	void FollowCamera();
	void MountHelmetLamp();
	void ApplyAnimState();
	void RefreshSuitPose();
	void DumpStandingHoldIfNeeded();
	void SetLeakMeshesPlaying(bool bPlaying);
	float ClipLength(UAnimSequence* Clip) const;
	bool ClipFinished() const;
	void LogMissing(const TCHAR* Key, const FString& Why);
	void LogFirstCameraFollow(const FTransform& SocketXform, const UCameraComponent* Camera);
	USkeletalMeshComponent* FindWornMesh(const TCHAR* ComponentName) const;
	static FRotator SocketToUnrealCameraRotation(const FTransform& SocketXform);
	bool bLoggedFirstCameraFollow = false;
	bool bLoggedMissingFollowSocket = false;
	bool bLoggedStandingHoldDump = false;
	bool bLoggedHoldPlaybackFail = false;
	bool bLoggedHoldArmMismatch = false;
};
