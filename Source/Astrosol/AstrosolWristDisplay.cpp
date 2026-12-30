#include "AstrosolWristDisplay.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "AstrosolSkyRig.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSurvivalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace AstrosolWrist
{
	// Layout units match the 11.2 by 7.6 cm screen. The target is drawn at twice that for sharp text.
	constexpr float Width = 448.0f;
	constexpr float Height = 304.0f;
	constexpr float DrawScale = 2.0f;
	constexpr float Left = 24.0f;
	constexpr float Right = Width - 24.0f;
	constexpr int32 PageCount = 3;
	constexpr float ScreenWidthCm = 11.2f;
	constexpr float ScreenHeightCm = 7.6f;
	// The socket sits 1 mm in front of the glass, along the screen normal.
	constexpr float ScreenPlaneBackCm = 0.1f;
	constexpr float TabTop = 8.0f;
	constexpr float TabHeight = 34.0f;
	constexpr float TabGap = 6.0f;
	constexpr float RadsBarMax = 12.0f;
	constexpr float HealthyBpm = 68.0f;
	constexpr float HurtBpm = 150.0f;
	constexpr float WaveSeconds = 2.4f;
	constexpr float VitalRow0 = 122.0f;
	constexpr float VitalRowStep = 32.0f;
	constexpr float SwitchRow0 = 64.0f;
	constexpr float SwitchRowH = 48.0f;
	const FName WristSocket(TEXT("WristDisplay_L"));
	const TCHAR* TabLabels[PageCount] = { TEXT("VITALS"), TEXT("ENV"), TEXT("SYSTEMS") };

	const FLinearColor Ink(0.80f, 0.92f, 0.90f);
	const FLinearColor Dim(0.32f, 0.45f, 0.45f);
	const FLinearColor Track(0.04f, 0.07f, 0.07f);
	const FLinearColor Hover(0.10f, 0.18f, 0.18f);
	const FLinearColor Green(0.12f, 0.90f, 0.25f);
	const FLinearColor Yellow(0.95f, 0.80f, 0.08f);
	const FLinearColor Orange(1.0f, 0.38f, 0.04f);
	const FLinearColor Red(1.0f, 0.08f, 0.06f);
	const FLinearColor Lime(0.60f, 0.90f, 0.12f);
	// Cool white for every healthy vitals bar.
	const FLinearColor CoolWhite(0.88f, 0.95f, 1.0f);
	constexpr float ArrowRoom = 22.0f;
	// Small enough to catch the slow core drift and lamp drain.
	constexpr float TrendEpsilon = 0.0005f;

	/** One SYSTEMS switch. Add a row here when another suit system can be toggled. */
	enum class ESwitch : uint8 { Climate, Count };

	struct FSwitchRow
	{
		ESwitch Id;
		const TCHAR* Label;
	};

	const FSwitchRow SwitchRows[] = {
		{ ESwitch::Climate, TEXT("CLIMATE") },
	};
	constexpr int32 SwitchCount = UE_ARRAY_COUNT(SwitchRows);

	FLinearColor AlertColor(EAstrosolAlert Alert, const FLinearColor& Normal)
	{
		return Alert == EAstrosolAlert::Harm ? Red : (Alert == EAstrosolAlert::Caution ? Orange : Normal);
	}

	FLinearColor HealthColor(float Health)
	{
		if (Health >= 75.0f) return Green;
		if (Health >= 50.0f) return Yellow;
		if (Health >= 25.0f) return Orange;
		return Red;
	}

	float Bump(float X, float Center, float Spread)
	{
		return FMath::Exp(-FMath::Square((X - Center) / Spread));
	}

	/** One heartbeat over 0 to 1. */
	float Heartbeat(float Phase)
	{
		return 0.12f * Bump(Phase, 0.18f, 0.035f)
			- 0.14f * Bump(Phase, 0.30f, 0.012f)
			+ 1.0f * Bump(Phase, 0.335f, 0.016f)
			- 0.28f * Bump(Phase, 0.375f, 0.016f)
			+ 0.22f * Bump(Phase, 0.58f, 0.05f);
	}

	float TabWidth()
	{
		return (Right - Left - TabGap * static_cast<float>(PageCount - 1)) / static_cast<float>(PageCount);
	}

	void TabRect(int32 Index, float& X, float& Y, float& W, float& H)
	{
		W = TabWidth();
		H = TabHeight;
		X = Left + static_cast<float>(Index) * (W + TabGap);
		Y = TabTop;
	}

	bool Contains(float Px, float Py, float X, float Y, float W, float H)
	{
		return Px >= X && Px <= X + W && Py >= Y && Py <= Y + H;
	}

	int32 TabAt(float X, float Y)
	{
		for (int32 Index = 0; Index < PageCount; ++Index)
		{
			float Tx, Ty, Tw, Th;
			TabRect(Index, Tx, Ty, Tw, Th);
			if (Contains(X, Y, Tx, Ty, Tw, Th))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	int32 SwitchAt(float X, float Y)
	{
		for (int32 Index = 0; Index < SwitchCount; ++Index)
		{
			const float RowY = SwitchRow0 + static_cast<float>(Index) * SwitchRowH;
			if (Contains(X, Y, Left, RowY, Right - Left, SwitchRowH - 4.0f))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	struct FPainter
	{
		const FGeometry& Geometry;
		FSlateWindowElementList& Out;
		int32 Layer;
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");

		FPaintGeometry At(float X, float Y, float W, float H) const
		{
			return Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y)));
		}

		void Box(float X, float Y, float W, float H, const FLinearColor& Color, int32 Depth = 1) const
		{
			if (W > 0.0f && H > 0.0f)
			{
				FSlateDrawElement::MakeBox(Out, Layer + Depth, At(X, Y, W, H), White, ESlateDrawEffect::None, Color);
			}
		}

		/** Align 0 is left, 0.5 center, 1 right. Y is the vertical middle. */
		void Text(const FString& Value, float X, float Y, float Size, const FLinearColor& Color, float Align = 0.0f) const
		{
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
			const FVector2f Extent = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value, Font);
			FSlateDrawElement::MakeText(Out, Layer + 3, At(X - Extent.X * Align, Y - Extent.Y * 0.5f, Extent.X, Extent.Y), Value, Font, ESlateDrawEffect::None, Color);
		}

		void Line(TArray<FVector2f> Points, const FLinearColor& Color, float Thickness) const
		{
			FSlateDrawElement::MakeLines(Out, Layer + 2, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness * DrawScale);
		}

		void Bar(float X, float Y, float W, float H, float Fill, const FLinearColor& Color) const
		{
			Box(X, Y, W, H, Track, 1);
			Box(X, Y, W * FMath::Clamp(Fill, 0.0f, 1.0f), H, Color, 2);
		}

		float Measure(const FString& Value, float Size) const
		{
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
			return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value, Font).X;
		}

		/** Up or down arrow centered on X, Y. Nothing when Dir is 0. */
		void Arrow(float X, float Y, int8 Dir, const FLinearColor& Color) const
		{
			if (Dir == 0)
			{
				return;
			}
			const float Tip = Y - 9.0f * Dir;
			const float Head = Tip + 7.0f * Dir;
			Line({ FVector2f(X, Y + 9.0f * Dir), FVector2f(X, Tip) }, Color, 3.0f);
			Line({ FVector2f(X - 7.0f, Head), FVector2f(X, Tip), FVector2f(X + 7.0f, Head) }, Color, 3.0f);
		}

		void Row(const TCHAR* Name, float Y, float Value, EAstrosolAlert Alert, int8 Dir) const
		{
			const FLinearColor Label = AlertColor(Alert, Ink);
			// Round up so a stat that still has some left never reads 0.
			const float Shown = Value > 0.0f ? FMath::Max(FMath::RoundToFloat(Value), 1.0f) : 0.0f;
			Text(Name, Left, Y, 16.0f, Label);
			Bar(Left + 112.0f, Y - 7.0f, 218.0f - ArrowRoom, 14.0f, Value / 100.0f, AlertColor(Alert, CoolWhite));
			Text(FString::Printf(TEXT("%.0f"), Shown), Right - ArrowRoom, Y, 17.0f, Label, 1.0f);
			Arrow(Right - 8.0f, Y, Dir, Label);
		}

		void Toggle(float X, float Y, bool bOn) const
		{
			constexpr float Tw = 44.0f;
			constexpr float Th = 22.0f;
			Box(X, Y, Tw, Th, bOn ? Lime : Track, 2);
			const float Knob = 16.0f;
			const float KnobX = bOn ? X + Tw - Knob - 3.0f : X + 3.0f;
			Box(KnobX, Y + 3.0f, Knob, Knob, bOn ? Ink : Dim, 3);
		}
	};
}

FAstrosolVitals FAstrosolVitals::Read(const UAstrosolSurvivalComponent& Survival)
{
	FAstrosolVitals V;
	V.Health = Survival.GetHealth();
	V.Oxygen = Survival.GetOxygen();
	V.Energy = Survival.GetSuitEnergy();
	V.Hunger = Survival.GetHunger();
	V.Thirst = Survival.GetThirst();
	V.Integrity = Survival.GetSuitIntegrity();
	V.Hydrogen = Survival.GetHydrogen();
	V.Rads = Survival.GetRadsPerSecond();
	V.Dose = Survival.GetRadiationDose();
	V.ExposureC = Survival.GetExposureTempC();
	V.CoreC = Survival.GetCoreTempC();
	V.AltitudeM = Survival.GetElevationMeters();
	return V;
}

FAstrosolVitalLimits FAstrosolVitalLimits::Load()
{
	using AstrosolGameConfig::GetFloat;
	FAstrosolVitalLimits L;
	L.LowHealth = GetFloat(TEXT("warn_health_below"), L.LowHealth);
	L.LowOxygen = GetFloat(TEXT("warn_oxygen_below"), L.LowOxygen);
	L.LowEnergy = GetFloat(TEXT("warn_energy_below"), L.LowEnergy);
	L.LowHunger = GetFloat(TEXT("warn_hunger_below"), L.LowHunger);
	L.LowThirst = GetFloat(TEXT("warn_thirst_below"), L.LowThirst);
	L.LowIntegrity = GetFloat(TEXT("warn_integrity_below"), L.LowIntegrity);
	L.DoseCaution = GetFloat(TEXT("warn_dose_at"), L.DoseCaution);
	L.DoseWarn = GetFloat(TEXT("dose_light_at"), L.DoseWarn);
	L.DoseHeavy = GetFloat(TEXT("dose_heavy_at"), L.DoseHeavy);
	L.CoreCautionMinC = GetFloat(TEXT("warn_core_below"), L.CoreCautionMinC);
	L.CoreCautionMaxC = GetFloat(TEXT("warn_core_above"), L.CoreCautionMaxC);
	L.CoreMinC = GetFloat(TEXT("core_safe_min"), L.CoreMinC);
	L.CoreMaxC = GetFloat(TEXT("core_safe_max"), L.CoreMaxC);
	L.HydrogenWarn = GetFloat(TEXT("hydrogen_warn_percent"), L.HydrogenWarn);
	L.HydrogenCritical = GetFloat(TEXT("hydrogen_critical_percent"), L.HydrogenCritical);
	return L;
}

EAstrosolAlert FAstrosolVitalLimits::Supply(float Value, float Low)
{
	if (Value <= 0.0f) return EAstrosolAlert::Harm;
	return Value < Low ? EAstrosolAlert::Caution : EAstrosolAlert::None;
}

EAstrosolAlert FAstrosolVitalLimits::Dose(float Value) const
{
	if (Value >= DoseWarn) return EAstrosolAlert::Harm;
	return Value >= DoseCaution ? EAstrosolAlert::Caution : EAstrosolAlert::None;
}

EAstrosolAlert FAstrosolVitalLimits::Core(float Value) const
{
	if (Value < CoreMinC || Value > CoreMaxC) return EAstrosolAlert::Harm;
	return Value < CoreCautionMinC || Value > CoreCautionMaxC ? EAstrosolAlert::Caution : EAstrosolAlert::None;
}

EAstrosolAlert FAstrosolVitalLimits::Hydrogen(float Value) const
{
	if (Value <= HydrogenCritical) return EAstrosolAlert::Harm;
	return Value <= HydrogenWarn ? EAstrosolAlert::Caution : EAstrosolAlert::None;
}

EAstrosolAlert FAstrosolVitalLimits::Health(float Value) const
{
	if (Value <= 0.0f) return EAstrosolAlert::Harm;
	return Value < LowHealth ? EAstrosolAlert::Caution : EAstrosolAlert::None;
}

EAstrosolAlert FAstrosolVitalLimits::StatAlert(EAstrosolAlarmStat Stat, const FAstrosolVitals& V) const
{
	switch (Stat)
	{
	case EAstrosolAlarmStat::Health: return Health(V.Health);
	case EAstrosolAlarmStat::Oxygen: return Supply(V.Oxygen, LowOxygen);
	case EAstrosolAlarmStat::Water: return Supply(V.Thirst, LowThirst);
	case EAstrosolAlarmStat::Food: return Supply(V.Hunger, LowHunger);
	case EAstrosolAlarmStat::Energy: return Supply(V.Energy, LowEnergy);
	case EAstrosolAlarmStat::Integrity: return Supply(V.Integrity, LowIntegrity);
	case EAstrosolAlarmStat::Hydrogen: return Hydrogen(V.Hydrogen);
	case EAstrosolAlarmStat::Dose: return Dose(V.Dose);
	case EAstrosolAlarmStat::Core: return Core(V.CoreC);
	default: return EAstrosolAlert::None;
	}
}

EAstrosolAlarm FAstrosolVitalLimits::AlarmFromAlert(EAstrosolAlert Alert, bool bCriticalStat) const
{
	if (Alert == EAstrosolAlert::None)
	{
		return EAstrosolAlarm::None;
	}
	if (bCriticalStat)
	{
		return Alert == EAstrosolAlert::Harm ? EAstrosolAlarm::Critical : EAstrosolAlarm::Major;
	}
	return Alert == EAstrosolAlert::Harm ? EAstrosolAlarm::Major : EAstrosolAlarm::Minor;
}

EAstrosolAlarm FAstrosolVitalLimits::StatAlarm(EAstrosolAlarmStat Stat, const FAstrosolVitals& V) const
{
	if (Stat == EAstrosolAlarmStat::Dose)
	{
		// Dose has three steps: an early warning, light damage, and heavy damage.
		if (V.Dose >= DoseHeavy) return EAstrosolAlarm::Critical;
		if (V.Dose >= DoseWarn) return EAstrosolAlarm::Major;
		return V.Dose >= DoseCaution ? EAstrosolAlarm::Minor : EAstrosolAlarm::None;
	}
	const bool bCritical =
		Stat == EAstrosolAlarmStat::Health
		|| Stat == EAstrosolAlarmStat::Oxygen
		|| Stat == EAstrosolAlarmStat::Water
		|| Stat == EAstrosolAlarmStat::Integrity
		|| Stat == EAstrosolAlarmStat::Core;
	return AlarmFromAlert(StatAlert(Stat, V), bCritical);
}

EAstrosolAlarm FAstrosolVitalLimits::WorstAlarm(const FAstrosolVitals& V) const
{
	EAstrosolAlarm Worst = EAstrosolAlarm::None;
	for (int32 Index = 0; Index < static_cast<int32>(EAstrosolAlarmStat::Count); ++Index)
	{
		const EAstrosolAlarm Alarm = StatAlarm(static_cast<EAstrosolAlarmStat>(Index), V);
		if (static_cast<uint8>(Alarm) > static_cast<uint8>(Worst))
		{
			Worst = Alarm;
		}
	}
	return Worst;
}

class SAstrosolWristScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SAstrosolWristScreen) {}
	SLATE_END_ARGS()

	FAstrosolVitals Vitals;
	FAstrosolVitalLimits Limits;
	FAstrosolVitalTrends Trends;
	FString Clock;
	int32 Page = 0;
	float Beat = 100.0f;
	int32 HoverTab = INDEX_NONE;
	int32 HoverSwitch = INDEX_NONE;
	bool bClimateOn = false;
	float ClimateCost = 0.0f;

	void Construct(const FArguments&) {}

	float BeatsPerSecond() const
	{
		return FMath::Lerp(AstrosolWrist::HurtBpm, AstrosolWrist::HealthyBpm, FMath::Clamp(Vitals.Health / 100.0f, 0.0f, 1.0f)) / 60.0f;
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(AstrosolWrist::Width, AstrosolWrist::Height);
	}

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		using namespace AstrosolWrist;
		const FPainter P{ Geometry, Out, Layer };
		P.Box(0.0f, 0.0f, Width, Height, FLinearColor::Black, 0);
		PaintTabs(P);
		if (Page == 0)
		{
			PaintVitals(P);
		}
		else if (Page == 1)
		{
			PaintEnvironment(P);
		}
		else
		{
			PaintSystems(P);
		}
		return Layer + 4;
	}

	bool SetHover(int32 Tab, int32 SwitchIndex)
	{
		if (HoverTab == Tab && HoverSwitch == SwitchIndex)
		{
			return false;
		}
		HoverTab = Tab;
		HoverSwitch = SwitchIndex;
		return true;
	}

private:
	void PaintTabs(const AstrosolWrist::FPainter& P) const
	{
		using namespace AstrosolWrist;
		for (int32 Index = 0; Index < PageCount; ++Index)
		{
			float X, Y, W, H;
			TabRect(Index, X, Y, W, H);
			const bool bActive = Index == Page;
			const bool bHover = Index == HoverTab;
			P.Box(X, Y, W, H, bActive ? Hover : (bHover ? Hover : Track), 1);
			if (bActive)
			{
				P.Box(X, Y + H - 4.0f, W, 4.0f, Ink, 2);
			}
			else if (bHover)
			{
				P.Box(X, Y, W, H, FLinearColor(0.14f, 0.24f, 0.24f), 2);
			}
			P.Text(TabLabels[Index], X + W * 0.5f, Y + H * 0.5f - (bActive ? 1.0f : 0.0f), 15.0f, bActive || bHover ? Ink : Dim, 0.5f);
		}
	}

	void PaintVitals(const AstrosolWrist::FPainter& P) const
	{
		using namespace AstrosolWrist;
		const FLinearColor Color = HealthColor(Vitals.Health);
		const float Wellness = FMath::Clamp(Vitals.Health / 100.0f, 0.0f, 1.0f);
		const float Amplitude = Vitals.Health > 0.0f ? FMath::Lerp(8.0f, 28.0f, Wellness) : 0.0f;
		const float Span = WaveSeconds * BeatsPerSecond();
		constexpr int32 Steps = 140;
		TArray<FVector2f> Points;
		Points.Reserve(Steps + 1);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float U = static_cast<float>(Step) / Steps;
			const float Phase = FMath::Frac(Beat - (1.0f - U) * Span);
			Points.Add(FVector2f(Left + U * 270.0f, 78.0f - Heartbeat(Phase) * Amplitude));
		}
		P.Line(MoveTemp(Points), Color, 3.5f);
		P.Text(FString::Printf(TEXT("%.0f%%"), Vitals.Health), Right, 72.0f, 26.0f, Color, 1.0f);

		using EStat = EAstrosolTrendStat;
		using L = FAstrosolVitalLimits;
		P.Row(TEXT("O2"), VitalRow0, Vitals.Oxygen, L::Supply(Vitals.Oxygen, Limits.LowOxygen), Trends.Get(EStat::Oxygen));
		P.Row(TEXT("WATER"), VitalRow0 + VitalRowStep, Vitals.Thirst, L::Supply(Vitals.Thirst, Limits.LowThirst), Trends.Get(EStat::Thirst));
		P.Row(TEXT("FOOD"), VitalRow0 + VitalRowStep * 2.0f, Vitals.Hunger, L::Supply(Vitals.Hunger, Limits.LowHunger), Trends.Get(EStat::Hunger));
		P.Row(TEXT("POWER"), VitalRow0 + VitalRowStep * 3.0f, Vitals.Energy, L::Supply(Vitals.Energy, Limits.LowEnergy), Trends.Get(EStat::Energy));
		P.Row(TEXT("SUIT"), VitalRow0 + VitalRowStep * 4.0f, Vitals.Integrity, L::Supply(Vitals.Integrity, Limits.LowIntegrity), Trends.Get(EStat::Integrity));
		P.Row(TEXT("H2"), VitalRow0 + VitalRowStep * 5.0f, Vitals.Hydrogen, Limits.Hydrogen(Vitals.Hydrogen), Trends.Get(EStat::Hydrogen));
	}

	void PaintEnvironment(const AstrosolWrist::FPainter& P) const
	{
		using namespace AstrosolWrist;
		const float Span = Right - Left;
		P.Text(TEXT("RADIATION"), Left, 64.0f, 16.0f, Ink);
		P.Text(FString::Printf(TEXT("%.1f rad/s"), Vitals.Rads), Right, 64.0f, 18.0f, Ink, 1.0f);
		P.Bar(Left, 80.0f, Span, 10.0f, Vitals.Rads / RadsBarMax, Lime);

		const EAstrosolAlarm DoseAlarm = Limits.StatAlarm(EAstrosolAlarmStat::Dose, Vitals);
		const FLinearColor DoseTint = DoseAlarm == EAstrosolAlarm::Critical ? Red : (DoseAlarm == EAstrosolAlarm::Major ? Orange : Yellow);
		const FLinearColor DoseLabel = DoseAlarm == EAstrosolAlarm::None ? Ink : DoseTint;
		P.Text(TEXT("DOSE"), Left, 114.0f, 16.0f, DoseLabel);
		P.Text(FString::Printf(TEXT("%.0f"), Vitals.Dose), Right, 114.0f, 18.0f, DoseLabel, 1.0f);
		P.Bar(Left, 130.0f, Span, 10.0f, Vitals.Dose / 100.0f, DoseAlarm == EAstrosolAlarm::None ? Lime : DoseTint);
		P.Box(Left + Span * FMath::Clamp(Limits.DoseWarn / 100.0f, 0.0f, 1.0f), 126.0f, 2.0f, 18.0f, Ink, 3);
		P.Box(Left + Span * FMath::Clamp(Limits.DoseHeavy / 100.0f, 0.0f, 1.0f), 126.0f, 2.0f, 18.0f, Ink, 3);

		auto Cell = [&P](int32 Column, int32 RowIndex, const TCHAR* Name, const FString& Value, const FLinearColor& Color, int8 Dir)
		{
			const float X = Left + (Column + 0.5f) * (Right - Left) / 2.0f;
			const float Y = 168.0f + RowIndex * 64.0f;
			P.Text(Name, X, Y, 13.0f, Dim, 0.5f);
			P.Text(Value, X, Y + 28.0f, 21.0f, Color, 0.5f);
			if (Dir != 0)
			{
				P.Arrow(X + P.Measure(Value, 21.0f) * 0.5f + 14.0f, Y + 28.0f, Dir, Color);
			}
		};
		Cell(0, 0, TEXT("OUTSIDE"), FString::Printf(TEXT("%.0f\u00B0C"), Vitals.ExposureC), Ink, 0);
		Cell(1, 0, TEXT("CORE"), FString::Printf(TEXT("%.1f\u00B0"), Vitals.CoreC), AlertColor(Limits.Core(Vitals.CoreC), Green), Trends.Get(EAstrosolTrendStat::Core));
		Cell(0, 1, TEXT("ALTITUDE"), FString::Printf(TEXT("%.0f m"), Vitals.AltitudeM), Ink, 0);
		Cell(1, 1, TEXT("TIME"), Clock.IsEmpty() ? FString(TEXT("--:--")) : Clock, Ink, 0);
	}

	void PaintSystems(const AstrosolWrist::FPainter& P) const
	{
		using namespace AstrosolWrist;
		for (int32 Index = 0; Index < SwitchCount; ++Index)
		{
			const FSwitchRow& Row = SwitchRows[Index];
			const float Y = SwitchRow0 + static_cast<float>(Index) * SwitchRowH;
			const float H = SwitchRowH - 4.0f;
			const bool bHover = Index == HoverSwitch;
			P.Box(Left, Y, Right - Left, H, bHover ? Hover : Track, 1);
			P.Text(Row.Label, Left + 12.0f, Y + H * 0.5f, 16.0f, bHover ? Ink : Dim);

			bool bOn = false;
			float Cost = 0.0f;
			if (Row.Id == ESwitch::Climate)
			{
				bOn = bClimateOn;
				Cost = ClimateCost;
			}
			const FString CostText = FString::Printf(TEXT("%.2f/s"), Cost);
			P.Text(CostText, Right - 64.0f, Y + H * 0.5f, 14.0f, bOn ? Ink : Dim, 1.0f);
			P.Toggle(Right - 52.0f, Y + (H - 22.0f) * 0.5f, bOn);
		}
	}
};

bool UAstrosolWristDisplay::Attach(USkeletalMeshComponent* Arm, USkeletalMeshComponent* Body)
{
	if (!FApp::CanEverRender() || !FSlateApplication::IsInitialized())
	{
		return false;
	}
	const int32 Slot = Arm ? Arm->GetMaterialIndex(TEXT("WristScreen")) : INDEX_NONE;
	Material = Slot != INDEX_NONE ? Arm->CreateDynamicMaterialInstance(Slot) : nullptr;
	if (!Material)
	{
		AstrosolLogFailure(TEXT("AstrosolWrist material"), TEXT("UAstrosolWristDisplay::Attach"),
			TEXT("The left arm has no WristScreen material, so the wrist display stays blank"));
		return false;
	}
	ScreenBody = Body;
	if (!ScreenBody || !ScreenBody->DoesSocketExist(AstrosolWrist::WristSocket))
	{
		AstrosolLogFailure(TEXT("AstrosolWrist socket"), TEXT("UAstrosolWristDisplay::Attach"),
			TEXT("WristDisplay_L is missing from the suit body, so the wrist screen cannot be clicked"));
	}

	Target = NewObject<UTextureRenderTarget2D>(this);
	Target->ClearColor = FLinearColor::Black;
	Target->Filter = TF_Bilinear;
	Target->InitCustomFormat(AstrosolWrist::Width * AstrosolWrist::DrawScale, AstrosolWrist::Height * AstrosolWrist::DrawScale, PF_B8G8R8A8, false);
	Target->UpdateResourceImmediate(true);
	Renderer = new FWidgetRenderer(false, true);
	Screen = SNew(SAstrosolWristScreen);
	Screen->Limits = FAstrosolVitalLimits::Load();
	TrendSeconds = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("wrist_trend_seconds"), 1.0f), 0.25f, 10.0f);

	Material->SetTextureParameterValue(TEXT("ScreenTexture"), Target);
	Material->SetScalarParameterValue(TEXT("Brightness"), FMath::Max(AstrosolGameConfig::GetFloat(TEXT("wrist_brightness"), 1.5f), 0.0f));
	return true;
}

void UAstrosolWristDisplay::Shutdown()
{
	if (Renderer)
	{
		BeginCleanup(Renderer);
		Renderer = nullptr;
	}
	Screen.Reset();
}

void UAstrosolWristDisplay::BeginDestroy()
{
	Shutdown();
	Super::BeginDestroy();
}

void UAstrosolWristDisplay::SetShown(bool bShow, const UAstrosolSurvivalComponent* Survival)
{
	if (bShow == bShown || !Screen.IsValid())
	{
		return;
	}
	bShown = bShow;
	if (bShown)
	{
		Refresh(Survival);
		Draw(0.0f);
	}
	else
	{
		ClearHover();
	}
}

void UAstrosolWristDisplay::TrackTrends(const FAstrosolVitals& V, double Now)
{
	constexpr int32 Count = static_cast<int32>(EAstrosolTrendStat::Count);
	FSample Sample;
	Sample.Time = Now;
	// Same order as EAstrosolTrendStat.
	const float Values[Count] = { V.Oxygen, V.Thirst, V.Hunger, V.Energy, V.Integrity, V.Hydrogen, V.CoreC };
	FMemory::Memcpy(Sample.Values, Values, sizeof(Values));

	// Keep one sample at or just before the start of the window as the baseline.
	// The slack stops timer jitter from flipping between three and four steps.
	const double Start = Now - TrendSeconds + 0.05;
	int32 Drop = 0;
	while (Drop + 1 < History.Num() && History[Drop + 1].Time <= Start)
	{
		++Drop;
	}
	History.RemoveAt(0, Drop, EAllowShrinking::No);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Change = History.Num() > 0 ? Values[Index] - History[0].Values[Index] : 0.0f;
		Screen->Trends.Dir[Index] = FMath::Abs(Change) > AstrosolWrist::TrendEpsilon ? (Change > 0.0f ? 1 : -1) : 0;
	}
	if (History.Num() == 0 || Now - History.Last().Time > 0.1)
	{
		History.Add(Sample);
	}
}

void UAstrosolWristDisplay::Refresh(const UAstrosolSurvivalComponent* Survival)
{
	UWorld* World = Survival ? Survival->GetWorld() : nullptr;
	if (!World || !Screen.IsValid())
	{
		return;
	}
	const FAstrosolVitals Vitals = FAstrosolVitals::Read(*Survival);
	TrackTrends(Vitals, World->GetTimeSeconds());
	if (!bShown)
	{
		return;
	}
	Screen->Vitals = Vitals;
	Screen->bClimateOn = Survival->IsClimateControlOn();
	Screen->ClimateCost = Survival->GetClimateEnergyPerSecond();
	if (!Sky.IsValid())
	{
		for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
		{
			Sky = *It;
			break;
		}
	}
	if (const AAstrosolSkyRig* Rig = Sky.Get())
	{
		Screen->Clock = Rig->GetClockText();
	}
	bDirty = true;
}

void UAstrosolWristDisplay::Advance(float DeltaSeconds)
{
	if (!bShown || !Screen.IsValid())
	{
		return;
	}
	Screen->Beat = 100.0f + FMath::Fmod(Screen->Beat - 100.0f + DeltaSeconds * Screen->BeatsPerSecond(), 1000.0f);
	if (bDirty || Screen->Page == 0)
	{
		Draw(DeltaSeconds);
	}
}

void UAstrosolWristDisplay::Draw(float DeltaSeconds)
{
	if (Renderer && Target && Screen.IsValid())
	{
		const FVector2D Size(AstrosolWrist::Width * AstrosolWrist::DrawScale, AstrosolWrist::Height * AstrosolWrist::DrawScale);
		Renderer->DrawWidget(Target.Get(), Screen.ToSharedRef(), AstrosolWrist::DrawScale, Size, DeltaSeconds);
		bDirty = false;
	}
}

bool UAstrosolWristDisplay::MouseToLayout(APlayerController* PC, FVector2D& OutLayout) const
{
	if (!PC || !ScreenBody || !ScreenBody->DoesSocketExist(AstrosolWrist::WristSocket))
	{
		return false;
	}

	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (!PC->GetMousePosition(MouseX, MouseY))
	{
		return false;
	}

	FVector RayOrigin;
	FVector RayDir;
	if (!PC->DeprojectScreenPositionToWorld(MouseX, MouseY, RayOrigin, RayDir))
	{
		return false;
	}

	const FTransform Socket = ScreenBody->GetSocketTransform(AstrosolWrist::WristSocket);
	const FVector Normal = Socket.GetUnitAxis(EAxis::X);
	const float Denom = FVector::DotProduct(RayDir, Normal);
	if (FMath::Abs(Denom) < 0.0001f)
	{
		return false;
	}
	const FVector PlaneOrigin = Socket.GetLocation() - Normal * AstrosolWrist::ScreenPlaneBackCm;
	const float HitT = FVector::DotProduct(PlaneOrigin - RayOrigin, Normal) / Denom;
	if (HitT <= 0.0f)
	{
		return false;
	}

	const FVector Hit = RayOrigin + RayDir * HitT;
	const FVector Local = Socket.InverseTransformPosition(Hit);
	// Mesh UVs and the socket: +Y is the player's left, +Z is the top of the screen.
	// Layout X grows to the player's right, layout Y grows down the screen.
	const float U = 0.5f - Local.Y / AstrosolWrist::ScreenWidthCm;
	const float V = 0.5f - Local.Z / AstrosolWrist::ScreenHeightCm;
	if (U < 0.0f || U > 1.0f || V < 0.0f || V > 1.0f)
	{
		return false;
	}
	OutLayout = FVector2D(U * AstrosolWrist::Width, V * AstrosolWrist::Height);
	return true;
}

void UAstrosolWristDisplay::UpdateHover(APlayerController* PC)
{
	if (!bShown || !Screen.IsValid())
	{
		return;
	}
	if ((!ScreenBody || !ScreenBody->DoesSocketExist(AstrosolWrist::WristSocket)) && !bLoggedMissingSocket)
	{
		bLoggedMissingSocket = true;
		AstrosolLogFailure(TEXT("AstrosolWrist hover"), TEXT("UAstrosolWristDisplay::UpdateHover"),
			TEXT("WristDisplay_L is missing, so the wrist screen cannot follow the mouse"));
	}

	int32 Tab = INDEX_NONE;
	int32 SwitchIndex = INDEX_NONE;
	FVector2D Layout;
	if (MouseToLayout(PC, Layout))
	{
		Tab = AstrosolWrist::TabAt(Layout.X, Layout.Y);
		if (Tab == INDEX_NONE && Screen->Page == 2)
		{
			SwitchIndex = AstrosolWrist::SwitchAt(Layout.X, Layout.Y);
		}
	}
	if (Screen->SetHover(Tab, SwitchIndex))
	{
		bDirty = true;
	}
}

void UAstrosolWristDisplay::HandleClick(APlayerController* PC, UAstrosolSurvivalComponent* Survival)
{
	if (!bShown || !Screen.IsValid())
	{
		return;
	}

	FVector2D Layout;
	if (!MouseToLayout(PC, Layout))
	{
		return;
	}

	const int32 Tab = AstrosolWrist::TabAt(Layout.X, Layout.Y);
	if (Tab != INDEX_NONE)
	{
		if (Screen->Page != Tab)
		{
			Screen->Page = Tab;
			Screen->HoverSwitch = INDEX_NONE;
			bDirty = true;
		}
	}
	else if (Screen->Page == 2)
	{
		const int32 SwitchIndex = AstrosolWrist::SwitchAt(Layout.X, Layout.Y);
		if (SwitchIndex != INDEX_NONE)
		{
			UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this);
			if (!Board)
			{
				Board = UAstrosolSoundBoard::Get(PC);
			}
			if (Board)
			{
				Board->PlaySuitClick();
			}
			if (Survival)
			{
				const AstrosolWrist::FSwitchRow& Row = AstrosolWrist::SwitchRows[SwitchIndex];
				if (Row.Id == AstrosolWrist::ESwitch::Climate)
				{
					Survival->SetClimateControl(!Survival->IsClimateControlOn());
				}
			}
		}
	}

	Refresh(Survival);
	UpdateHover(PC);
	Draw(0.0f);
}

void UAstrosolWristDisplay::ClearHover()
{
	if (Screen.IsValid() && Screen->SetHover(INDEX_NONE, INDEX_NONE))
	{
		bDirty = true;
	}
}

bool UAstrosolWristDisplay::ProjectCenterToViewport(APlayerController* PC, FVector2D& OutViewport) const
{
	if (!PC || !ScreenBody || !ScreenBody->DoesSocketExist(AstrosolWrist::WristSocket))
	{
		return false;
	}
	const FVector Center = ScreenBody->GetSocketTransform(AstrosolWrist::WristSocket).GetLocation();
	return PC->ProjectWorldLocationToScreen(Center, OutViewport, true);
}
