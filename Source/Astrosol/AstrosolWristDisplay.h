#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "AstrosolWristDisplay.generated.h"

class APlayerController;
class FWidgetRenderer;
class SAstrosolWristScreen;
class UAstrosolSurvivalComponent;
class UMaterialInstanceDynamic;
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
	/** Orange at or below warn, red at or below critical. Does not feed Overall. */
	EAstrosolAlert Hydrogen(float Value) const;
	/** The worst level across every stat. Hydrogen is left out on purpose. */
	EAstrosolAlert Overall(const FAstrosolVitals& Vitals) const;
};

/** Draws live vitals onto the screen on the suit's left forearm. */
UCLASS()
class ASTROSOL_API UAstrosolWristDisplay : public UObject
{
	GENERATED_BODY()

public:
	bool Attach(USkeletalMeshComponent* Arm, USkeletalMeshComponent* Body);
	void Shutdown();
	virtual void BeginDestroy() override;

	void SetShown(bool bShow, const UAstrosolSurvivalComponent* Survival);
	/** Called on the UI timer. Tracks trends even while hidden, so arrows are ready on raise. */
	void Refresh(const UAstrosolSurvivalComponent* Survival);
	/** Advances the heart wave. Called only while the screen is shown. */
	void Advance(float DeltaSeconds);
	/** Maps the mouse onto the screen. Call once a frame while the wrist is up. */
	void UpdateHover(APlayerController* PC);
	/** Left click on the raised screen. Tabs change page; a SYSTEMS row toggles its switch. */
	void HandleClick(APlayerController* PC, UAstrosolSurvivalComponent* Survival);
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

	void TrackTrends(const FAstrosolVitals& Vitals, double Now);
	void Draw(float DeltaSeconds);
	bool MouseToLayout(APlayerController* PC, FVector2D& OutLayout) const;
};
