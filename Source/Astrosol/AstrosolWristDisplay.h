#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "AstrosolWristDisplay.generated.h"

class APlayerController;
class FWidgetRenderer;
class SAstrosolWristScreen;
class UAstrosolSurvivalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class UTextureRenderTarget2D;

/** Suit vitals as the wrist screen and the HUD warnings read them. */
struct FAstrosolVitals
{
	float Health = 100.0f;
	float Oxygen = 100.0f;
	float Energy = 100.0f;
	float Hunger = 100.0f;
	float Thirst = 100.0f;
	float Integrity = 100.0f;
	float Hydrogen = 100.0f;
	float Rads = 0.0f;
	float Dose = 0.0f;
	float ExposureC = 0.0f;
	float CoreC = 37.0f;
	float AltitudeM = 0.0f;

	static FAstrosolVitals Read(const UAstrosolSurvivalComponent& Survival);
};

/** Stats that show a trend arrow on the wrist screen. */
enum class EAstrosolTrendStat : uint8 { Oxygen, Thirst, Hunger, Energy, Integrity, Hydrogen, Core, Count };

/** -1 falling, 0 steady, 1 rising. */
struct FAstrosolVitalTrends
{
	int8 Dir[static_cast<int32>(EAstrosolTrendStat::Count)] = {};
	int8 Get(EAstrosolTrendStat Stat) const { return Dir[static_cast<int32>(Stat)]; }
};

/** Ordered so the worse level compares higher. */
enum class EAstrosolAlert : uint8 { None, Caution, Harm };

/** Ordered so the worse alarm compares higher. */
enum class EAstrosolAlarm : uint8 { None, Minor, Major, Critical };

/** Stats that can raise an alarm. */
enum class EAstrosolAlarmStat : uint8
{
	Health,
	Oxygen,
	Water,
	Food,
	Energy,
	Integrity,
	Hydrogen,
	Dose,
	Core,
	Count
};

struct FAstrosolVitalLimits
{
	float LowHealth = 25.0f;
	float LowOxygen = 25.0f;
	float LowEnergy = 15.0f;
	float LowHunger = 15.0f;
	float LowThirst = 15.0f;
	float LowIntegrity = 20.0f;
	float DoseCaution = 35.0f;
	float DoseWarn = 50.0f;
	float DoseHeavy = 80.0f;
	float CoreCautionMinC = 34.5f;
	float CoreCautionMaxC = 39.5f;
	float CoreMinC = 33.0f;
	float CoreMaxC = 41.0f;
	float HydrogenWarn = 20.0f;
	float HydrogenCritical = 10.0f;

	static FAstrosolVitalLimits Load();
	/** Caution below Low, harm once empty. */
	static EAstrosolAlert Supply(float Value, float Low);
	EAstrosolAlert Dose(float Value) const;
	EAstrosolAlert Core(float Value) const;
	/** Orange at or below warn, red at or below critical. */
	EAstrosolAlert Hydrogen(float Value) const;
	/** Health stays Caution below warn_health_below, and Harm at or below 0. */
	EAstrosolAlert Health(float Value) const;
	EAstrosolAlert StatAlert(EAstrosolAlarmStat Stat, const FAstrosolVitals& Vitals) const;
	/** Maps Caution and Harm onto Minor/Major or Major/Critical. */
	EAstrosolAlarm AlarmFromAlert(EAstrosolAlert Alert, bool bCriticalStat) const;
	EAstrosolAlarm StatAlarm(EAstrosolAlarmStat Stat, const FAstrosolVitals& Vitals) const;
	/** The worst alarm across every stat, hydrogen included. */
	EAstrosolAlarm WorstAlarm(const FAstrosolVitals& Vitals) const;
};

/** What a screen shows. Wrist is the suit's own screen; the rest are fixed drop pod screens. */
enum class EAstrosolScreenKind : uint8 { Wrist, PodLife, PodNav, PodOutside };

/** Readings for the drop pod's outside screen. */
struct FAstrosolPodReadings
{
	float AltitudeM = 0.0f;
	float DescentMs = 0.0f;
	float OutsideC = 0.0f;
	float Rads = 0.0f;
	/** The landing spot and the way the pod faces, for the NAV map. */
	FVector GroundCm = FVector::ZeroVector;
	float HeadingDeg = 0.0f;
};

/** Draws live vitals onto the screen on the suit's left forearm, or onto a drop pod screen. */
UCLASS()
class ASTROSOL_API UAstrosolWristDisplay : public UObject
{
	GENERATED_BODY()

public:
	bool Attach(USkeletalMeshComponent* Arm, USkeletalMeshComponent* Body);
	/** Starts a drop pod screen. Aspect is width over height. */
	bool AttachPod(EAstrosolScreenKind Kind, UMaterialInterface* Base, float Aspect, float Brightness);
	UMaterialInstanceDynamic* GetMaterial() const { return Material; }
	void SetPodReadings(const FAstrosolPodReadings& Readings);
	void Shutdown();
	virtual void BeginDestroy() override;

	void SetShown(bool bShow, const UAstrosolSurvivalComponent* Survival);
	/** Called on the UI timer. Tracks trends even while hidden, so arrows are ready on raise. */
	void Refresh(const UAstrosolSurvivalComponent* Survival);
	/** Advances the heart wave and the map. Called only while the screen is shown. */
	void Advance(float DeltaSeconds);
	/** Maps the mouse onto the screen. Call once a frame while the wrist is up. */
	void UpdateHover(APlayerController* PC);
	/** Left click on the raised screen. Tabs change page; a SYSTEMS row toggles its switch. */
	void HandleClick(APlayerController* PC, UAstrosolSurvivalComponent* Survival);
	/** Moves through the pages, wrapping at either end. */
	void StepPage(int32 Step);
	void ClearHover();
	/** Viewport pixel of the screen center, for placing the cursor when the wrist opens. */
	bool ProjectCenterToViewport(APlayerController* PC, FVector2D& OutViewport) const;

private:
	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> Target;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> ScreenBody;

	FWidgetRenderer* Renderer = nullptr;
	TSharedPtr<SAstrosolWristScreen> Screen;
	bool bShown = false;
	bool bDirty = true;
	bool bLoggedMissingSocket = false;

	struct FSample
	{
		double Time = 0.0;
		float Values[static_cast<int32>(EAstrosolTrendStat::Count)] = {};
	};
	TArray<FSample> History;
	float TrendSeconds = 1.0f;
	TWeakObjectPtr<class AAstrosolSkyRig> Sky;
	TWeakObjectPtr<const AActor> Viewer;

	void TrackTrends(const FAstrosolVitals& Vitals, double Now);
	void Draw(float DeltaSeconds);
	void UpdateMap();
	void CreateTarget(float Tall = 304.0f);
	bool MouseToLayout(APlayerController* PC, FVector2D& OutLayout) const;
};
