#include "AstrosolDropPod.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolHudWidget.h"
#include "AstrosolItemContainer.h"
#include "AstrosolMoonInvoker.h"
#include "AstrosolRockField.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolWristDisplay.h"
#include "AstrosolSuitComponent.h"
#include "AstrosolWorldLayout.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"
#include "VoxelVector.h"
#include "VoxelWorld.h"

namespace AstrosolDropPod
{
	const TCHAR* BodyPath = TEXT("/Game/Astrosol/Vehicles/DropPod/Meshes/SM_DropPod_Body.SM_DropPod_Body");
	const TCHAR* HatchPath = TEXT("/Game/Astrosol/Vehicles/DropPod/Meshes/SM_DropPod_Hatch.SM_DropPod_Hatch");
	const TCHAR* SmokePath = TEXT("/Game/Astrosol/Vehicles/DropPod/Meshes/SM_DropPod_ThrusterSmoke.SM_DropPod_ThrusterSmoke");
	const TCHAR* StreakPath = TEXT("/Game/Astrosol/Vehicles/DropPod/Materials/M_DropPod_DustStreaks.M_DropPod_DustStreaks");

	const TCHAR* ScreenPath = TEXT("/Game/Astrosol/Equipment/SuitV2/Materials/MI_SuitV2_WristScreen.MI_SuitV2_WristScreen");

	// The flat faces of the painted screens on SM_DropPod_Body, in pod space.
	struct FScreenFace
	{
		EAstrosolScreenKind Kind;
		FVector Center;
		FVector Normal;
		FVector Right;
		FVector Up;
		double Width;
		double Height;
	};
	const FScreenFace ScreenFaces[] = {
		{ EAstrosolScreenKind::PodLife, FVector(53.2375, 56.7314, 149.0693), FVector(-0.6830, -0.6830, 0.2588), FVector(-0.7071, 0.7071, 0.0), FVector(0.1830, 0.1830, 0.9659), 26.2, 21.2 },
		{ EAstrosolScreenKind::PodNav, FVector(32.7314, 77.2375, 149.0693), FVector(-0.6830, -0.6830, 0.2588), FVector(-0.7071, 0.7071, 0.0), FVector(0.1830, 0.1830, 0.9659), 26.2, 21.2 },
		{ EAstrosolScreenKind::PodOutside, FVector(24.8429, 68.6419, 134.8864), FVector(-0.2418, -0.2418, 0.9397), FVector(-0.7071, 0.7071, 0.0), FVector(0.6645, 0.6645, 0.3420), 21.0, 17.0 },
		{ EAstrosolScreenKind::PodOutside, FVector(-14.0605, 100.0457, 180.0), FVector(0.1392, -0.9903, 0.0), FVector(-0.9903, -0.1392, 0.0), FVector(0.0, 0.0, 1.0), 30.0, 22.0 },
	};
	constexpr double ScreenLiftCm = 0.15;
	constexpr float ScreenRefreshStep = 0.2f;

	// Measured on SM_DropPod_Hatch, in pod space.
	const FVector EjectButton(94.4, 0.0, 118.0);
	const FVector AlarmMount(75.0, 0.0, 240.0);

	// Measured on SM_DropPod_Body. The locker box is in the frame of the SupplyLocker socket,
	// whose +X points out of the locker door.
	const FVector LockerMin(-44.0, -26.0, -26.0);
	const FVector LockerMax(0.0, 26.0, 26.0);
	constexpr double CabinRadiusCm = 105.0;
	constexpr double DoorHalfWidthCm = 56.0;
	constexpr double DoorBottomCm = 74.0;
	constexpr double DoorTopCm = 232.0;

	/** Distance along a ray to where it enters Box, or a negative number on a miss. */
	double RayToBox(const FBox& Box, const FVector& Start, const FVector& Dir)
	{
		double Near = 0.0;
		double Far = TNumericLimits<double>::Max();
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Dir[Axis]) < 1e-6)
			{
				if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])
				{
					return -1.0;
				}
				continue;
			}
			double A = (Box.Min[Axis] - Start[Axis]) / Dir[Axis];
			double B = (Box.Max[Axis] - Start[Axis]) / Dir[Axis];
			if (A > B)
			{
				Swap(A, B);
			}
			Near = FMath::Max(Near, A);
			Far = FMath::Min(Far, B);
			if (Near > Far)
			{
				return -1.0;
			}
		}
		return Near;
	}

	/** True when a look from outside the cabin reaches Target through the doorway. */
	bool SeesThroughDoor(const FVector& Eye, const FVector& Target)
	{
		const FVector2D From(Eye.X, Eye.Y);
		if (From.Size() <= CabinRadiusCm && Eye.Z > DoorBottomCm - 10.0 && Eye.Z < 270.0)
		{
			return true;
		}
		const FVector2D Step(Target.X - Eye.X, Target.Y - Eye.Y);
		const double A = Step.SizeSquared();
		const double B = 2.0 * FVector2D::DotProduct(From, Step);
		const double C = From.SizeSquared() - CabinRadiusCm * CabinRadiusCm;
		const double Disc = B * B - 4.0 * A * C;
		if (A < 1e-6 || Disc < 0.0)
		{
			return false;
		}
		const double T = FMath::Clamp((-B - FMath::Sqrt(Disc)) / (2.0 * A), 0.0, 1.0);
		const FVector Entry = FMath::Lerp(Eye, Target, T);
		return Entry.X > 0.0 && FMath::Abs(Entry.Y) <= DoorHalfWidthCm + 8.0
			&& Entry.Z >= DoorBottomCm && Entry.Z <= DoorTopCm;
	}

	constexpr float StreakHalfSpanCm = 500.0f;
	constexpr float StreakInnerCm = 150.0f;
	constexpr float StreakOuterCm = 650.0f;
	constexpr float StreakArcDeg = 115.0f;
	constexpr int32 StreakSortPriority = 7;
	constexpr float TimerStep = 0.1f;
	constexpr float HatchRestLimitSeconds = 8.0f;
	constexpr float HatchStillAfterSeconds = 1.5f;
	constexpr float HatchLostBelowCm = 1500.0f;
	constexpr float HatchClearCm = 130.0f;
	constexpr float MaxGetUpSeconds = 12.0f; // Safety cap; the pod_fall clip runs about 8 s.
	constexpr float MaxStepSeconds = 0.1f;
	constexpr float EarthGravityMs2 = 9.8f;
	constexpr float DefaultGravityMs2 = 5.0f;
	constexpr float MinGravityMs2 = 0.5f;
	// Fades in seconds. The alarm cuts off fast, as the cabin air leaves with the hatch.
	constexpr float AlarmSoundFade = 0.15f;
	constexpr float RattleSoundFade = 0.3f;
	constexpr float ThrusterSoundIn = 0.15f;
	constexpr float ThrusterSoundFade = 0.4f;

	float ReadGravityMs2(const UWorld* World)
	{
		if (World)
		{
			const float WorldGravityMs2 = -World->GetGravityZ() / 100.0f;
			if (FMath::IsFinite(WorldGravityMs2) && WorldGravityMs2 >= MinGravityMs2)
			{
				return WorldGravityMs2;
			}
		}

		float GravityMs2 = AstrosolGameConfig::GetFloat(TEXT("gravity"), DefaultGravityMs2);
		if (!FMath::IsFinite(GravityMs2) || GravityMs2 <= 0.0f)
		{
			AstrosolLogFailure(
				TEXT("AstrosolDropPod gravity"),
				TEXT("AstrosolDropPod::ReadGravityMs2"),
				FString::Printf(TEXT("gravity %.3f is not a usable downward acceleration; using %.3f"), GravityMs2, DefaultGravityMs2));
			GravityMs2 = DefaultGravityMs2;
		}
		return FMath::Max(GravityMs2, MinGravityMs2);
	}

	float HatchLaunchScale(float GravityMs2)
	{
		return FMath::Sqrt(GravityMs2 / EarthGravityMs2);
	}

	float HatchTimeScale(float GravityMs2)
	{
		return FMath::Sqrt(EarthGravityMs2 / GravityMs2);
	}

	float Cfg(const TCHAR* Key, float Fallback, float Min, float Max)
	{
		const float Value = AstrosolGameConfig::GetFloat(Key, Fallback);
		const float Clamped = FMath::Clamp(Value, Min, Max);
		if (Clamped != Value)
		{
			AstrosolLogFailure(
				TEXT("AstrosolDropPod config"),
				TEXT("AAstrosolDropPod::ReadSettings"),
				FString::Printf(TEXT("%s %.3f is outside [%.3f, %.3f]; using %.3f"), Key, Value, Min, Max, Clamped));
		}
		return Clamped;
	}

	template <typename T>
	T* LoadPart(const TCHAR* Path)
	{
		T* Part = LoadObject<T>(nullptr, Path);
		if (!Part)
		{
			AstrosolLogFailure(
				TEXT("AstrosolDropPod asset"),
				TEXT("AAstrosolDropPod"),
				FString::Printf(TEXT("Missing drop pod asset %s"), Path));
		}
		return Part;
	}

	float Ease(float T)
	{
		const float C = FMath::Clamp(T, 0.0f, 1.0f);
		return C * C * (3.0f - 2.0f * C);
	}

	/** Distance covered while speed eases from 0 to Speed over RampSeconds. */
	float RampDistance(float Seconds, float Speed, float RampSeconds)
	{
		const float U = FMath::Clamp(Seconds / RampSeconds, 0.0f, 1.0f);
		return Speed * RampSeconds * (U * U * U - 0.5f * U * U * U * U);
	}

	/** Distance covered while slowing evenly from From to To over Duration. */
	float SlowDistance(float Seconds, float From, float To, float Duration)
	{
		const float S = FMath::Clamp(Seconds, 0.0f, Duration);
		return From * S + 0.5f * (To - From) * S * S / Duration;
	}

	void SetupLight(UPointLightComponent* Light, const FVector& At, const FLinearColor& Color, float Candelas)
	{
		Light->SetRelativeLocation(At);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Candelas);
		Light->SetLightColor(Color);
		Light->SetAttenuationRadius(400.0f);
		Light->SetSourceRadius(8.0f);
		Light->SetCastShadows(true);
		Light->SetCastVolumetricShadow(false);
	}
}

AAstrosolDropPod::AAstrosolDropPod()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	// The cabin surrounds the camera, so it must not cull the terrain seen through the windows.
	Body->bUseAsOccluder = false;
	SetRootComponent(Body);

	Hatch = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hatch"));
	Hatch->SetMobility(EComponentMobility::Movable);
	Hatch->SetupAttachment(Body);
	Hatch->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Hatch->bUseAsOccluder = false;

	Smoke = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Smoke"));
	Smoke->SetMobility(EComponentMobility::Movable);
	Smoke->SetupAttachment(Body);
	Smoke->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Smoke->SetCastShadow(false);
	Smoke->bUseAsOccluder = false;
	Smoke->SetVisibility(false);

	Streaks = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Streaks"));
	Streaks->SetupAttachment(Body);
	Streaks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Streaks->SetCastShadow(false);
	Streaks->bUseAsOccluder = false;
	Streaks->SetVisibility(false);

	ScreenMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Screens"));
	ScreenMesh->SetupAttachment(Body);
	ScreenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ScreenMesh->SetCastShadow(false);
	ScreenMesh->bUseAsOccluder = false;

	CabinLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CabinLight"));
	CabinLight->SetMobility(EComponentMobility::Movable);
	CabinLight->SetupAttachment(Body);

	AlarmLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("AlarmLight"));
	AlarmLight->SetMobility(EComponentMobility::Movable);
	AlarmLight->SetupAttachment(Body);
	AlarmLight->SetVisibility(false);

	Locker = CreateDefaultSubobject<UAstrosolContainerComponent>(TEXT("Locker"));
}

bool AAstrosolDropPod::IsEnabled()
{
	return AstrosolGameConfig::GetInt(TEXT("drop_pod_enabled"), 1) != 0;
}

float AAstrosolDropPod::CabinTempC()
{
	return AstrosolGameConfig::GetFloat(TEXT("drop_pod_cabin_c"), 21.0f);
}

AAstrosolDropPod* AAstrosolDropPod::SpawnForLanding(AVoxelWorld* InWorld)
{
	if (!InWorld || !InWorld->IsCreated() || !InWorld->GetWorld())
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod world"), TEXT("AAstrosolDropPod::SpawnForLanding"), TEXT("The voxel world is not ready"));
		return nullptr;
	}
	const TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = FAstrosolWorldLayout::Find(InWorld);
	FAstrosolWorldFeature Feature;
	if (!Layout || !Layout->FindDropPodLanding(Feature))
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod landing"), TEXT("AAstrosolDropPod::SpawnForLanding"), TEXT("The world layout has no landing spot"));
		return nullptr;
	}

	const FTransform Spot(InWorld->GetActorQuat() * Feature.Rotation, InWorld->LocalToGlobalFloat(FVoxelVector(Feature.VoxelLocation)));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAstrosolDropPod* Pod = InWorld->GetWorld()->SpawnActor<AAstrosolDropPod>(AAstrosolDropPod::StaticClass(), Spot, Params);
	if (!Pod)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod spawn"), TEXT("AAstrosolDropPod::SpawnForLanding"), TEXT("Could not spawn the drop pod actor"));
		return nullptr;
	}
	if (!Pod->Assemble(InWorld, Spot))
	{
		Pod->Destroy();
		return nullptr;
	}
	return Pod;
}

void AAstrosolDropPod::ReadSettings()
{
	using AstrosolDropPod::Cfg;
	FSettings& S = Settings;
	S.SinkCm = Cfg(TEXT("drop_pod_sink_cm"), 8.0f, -50.0f, 60.0f);
	S.StartHeightCm = Cfg(TEXT("drop_pod_start_height_m"), 500.0f, 1.0f, 2000.0f) * 100.0f;
	S.FadeInSeconds = Cfg(TEXT("drop_pod_fade_in_s"), 0.6f, 0.0f, 10.0f);
	S.HoldSeconds = Cfg(TEXT("drop_pod_hold_s"), 4.0f, 0.0f, 120.0f);
	S.FallSpeedCm = Cfg(TEXT("drop_pod_fall_speed"), 28.0f, 1.0f, 500.0f) * 100.0f;
	S.FallRampSeconds = Cfg(TEXT("drop_pod_fall_ramp_s"), 2.5f, 0.1f, 60.0f);
	S.BrakeHeightCm = Cfg(TEXT("drop_pod_brake_height_m"), 70.0f, 0.5f, 2000.0f) * 100.0f;
	S.SettleHeightCm = Cfg(TEXT("drop_pod_settle_height_m"), 4.0f, 0.1f, 500.0f) * 100.0f;
	S.SettleSpeedCm = Cfg(TEXT("drop_pod_settle_speed"), 1.5f, 0.1f, 50.0f) * 100.0f;
	S.EjectDelaySeconds = Cfg(TEXT("drop_pod_hatch_delay_s"), 1.0f, 0.0f, 60.0f);
	S.EjectAimCm = Cfg(TEXT("drop_pod_eject_aim_cm"), 20.0f, 2.0f, 200.0f);
	S.LookArcDeg = Cfg(TEXT("drop_pod_look_arc_deg"), 160.0f, 10.0f, 360.0f);
	S.ExitDelaySeconds = Cfg(TEXT("drop_pod_exit_delay_s"), 1.0f, 0.0f, 60.0f);
	S.ExitSeconds = Cfg(TEXT("drop_pod_exit_s"), 1.2f, 0.1f, 20.0f);
	S.RumbleDeg = Cfg(TEXT("drop_pod_rumble_deg"), 0.25f, 0.0f, 10.0f);
	S.ThrustShakeDeg = Cfg(TEXT("drop_pod_thrust_shake_deg"), 0.7f, 0.0f, 10.0f);
	S.SettleShake = Cfg(TEXT("drop_pod_settle_shake"), 0.25f, 0.0f, 1.0f);
	S.BumpCm = Cfg(TEXT("drop_pod_touchdown_bump_cm"), 1.0f, 0.0f, 40.0f);
	S.StreakCount = FMath::RoundToInt(Cfg(TEXT("drop_pod_streak_count"), 700.0f, 0.0f, 5000.0f));
	S.WispCount = FMath::RoundToInt(Cfg(TEXT("drop_pod_wisp_count"), 60.0f, 0.0f, 500.0f));
	S.DustSpeedCm = Cfg(TEXT("drop_pod_dust_speed"), 22.0f, 0.0f, 200.0f) * 100.0f;
	S.StreakWidthCm = Cfg(TEXT("drop_pod_streak_width_cm"), 1.6f, 0.1f, 50.0f);
	S.StreakLengthCm = Cfg(TEXT("drop_pod_streak_length_cm"), 70.0f, 1.0f, 500.0f);
	S.WispSizeCm = Cfg(TEXT("drop_pod_wisp_size_cm"), 140.0f, 1.0f, 1000.0f);
	S.DustOpacity = Cfg(TEXT("drop_pod_dust_opacity"), 0.85f, 0.0f, 1.0f);
	S.DustBrightness = Cfg(TEXT("drop_pod_dust_brightness"), 0.8f, 0.0f, 20.0f);
	S.LightCd = Cfg(TEXT("drop_pod_light_cd"), 10.0f, 0.0f, 10000.0f);
	S.LightColor = AstrosolGameConfig::GetColor(TEXT("drop_pod_light_color"), FLinearColor(1.0f, 0.95f, 0.88f));
	S.AlarmCd = Cfg(TEXT("drop_pod_alarm_cd"), 25.0f, 0.0f, 10000.0f);
	S.AlarmColor = AstrosolGameConfig::GetColor(TEXT("drop_pod_alarm_color"), FLinearColor(1.0f, 0.04f, 0.02f));
	S.AlarmPeriodSeconds = Cfg(TEXT("drop_pod_alarm_period_s"), 2.0f, 0.1f, 60.0f);
	S.HatchVelocityCm = FVector(
		Cfg(TEXT("drop_pod_hatch_forward"), 3.6f, 0.0f, 50.0f),
		Cfg(TEXT("drop_pod_hatch_side"), 1.3f, -50.0f, 50.0f),
		Cfg(TEXT("drop_pod_hatch_up"), 1.6f, -50.0f, 50.0f)) * 100.0;
	S.HatchSpinDeg = Cfg(TEXT("drop_pod_hatch_spin"), 160.0f, -2000.0f, 2000.0f);
	S.SmokeFadeSeconds = Cfg(TEXT("drop_pod_smoke_fade_s"), 30.0f, 0.0f, 600.0f);
	S.SettleSound = Cfg(TEXT("pod_settle_volume"), 0.6f, 0.0f, 1.0f);

	const FKey Key = AstrosolGameConfig::GetBind(TEXT("eject"), EKeys::E);
	PromptText = FString::Printf(TEXT("Press %s to eject"), *Key.GetDisplayName(false).ToString());
}

void AAstrosolDropPod::PlanDescent()
{
	const FSettings& S = Settings;
	FDescent& D = Descent;
	D.BrakeHeight = FMath::Min(S.BrakeHeightCm, S.StartHeightCm);
	D.SettleHeight = FMath::Min(S.SettleHeightCm, D.BrakeHeight * 0.8f);
	if (D.BrakeHeight != S.BrakeHeightCm || D.SettleHeight != S.SettleHeightCm)
	{
		AstrosolLogFailure(
			TEXT("AstrosolDropPod descent"),
			TEXT("AAstrosolDropPod::PlanDescent"),
			FString::Printf(TEXT("Descent heights overlap; braking at %.1f m and settling at %.1f m"), D.BrakeHeight / 100.0f, D.SettleHeight / 100.0f));
	}

	const float FallDistance = S.StartHeightCm - D.BrakeHeight;
	D.RampSeconds = S.FallRampSeconds;
	// A short fall never reaches full speed.
	D.FallSpeed = FMath::Min(S.FallSpeedCm, 2.0f * FallDistance / D.RampSeconds);
	D.SettleSpeed = FMath::Min(S.SettleSpeedCm, S.FallSpeedCm);
	if (FallDistance > 1.0f)
	{
		D.SettleSpeed = FMath::Min(D.SettleSpeed, D.FallSpeed);
		D.FallSeconds = D.RampSeconds + FMath::Max(FallDistance - 0.5f * D.FallSpeed * D.RampSeconds, 0.0f) / D.FallSpeed;
	}
	else
	{
		D.FallSpeed = S.FallSpeedCm;
		D.FallSeconds = 0.0f;
	}
	D.BrakeSeconds = FMath::Max(2.0f * (D.BrakeHeight - D.SettleHeight) / (D.FallSpeed + D.SettleSpeed), 0.01f);
	D.SettleSeconds = FMath::Max(2.0f * D.SettleHeight / D.SettleSpeed, 0.01f);
}

void AAstrosolDropPod::SetHeight(float HeightCm)
{
	SetActorLocation(Landing.GetLocation() + FVector(0.0, 0.0, FMath::Max(HeightCm, 0.0f)));
}

void AAstrosolDropPod::StartThrusters()
{
	EnterPhase(EPhase::Braking);
	PlayCue(EAstrosolDropPodCue::ThrustersStart);
	Kick(0.6f, 4.0f);
}

FVector AAstrosolDropPod::SocketOr(FName Socket, const FVector& Fallback) const
{
	if (Body->DoesSocketExist(Socket))
	{
		return Body->GetSocketTransform(Socket, RTS_Component).GetLocation();
	}
	AstrosolLogFailure(
		TEXT("AstrosolDropPod socket"),
		TEXT("AAstrosolDropPod::SocketOr"),
		FString::Printf(TEXT("SM_DropPod_Body has no %s socket; using the built-in position"), *Socket.ToString()));
	return Fallback;
}

bool AAstrosolDropPod::Assemble(AVoxelWorld* InWorld, const FTransform& InLanding)
{
	using namespace AstrosolDropPod;
	UStaticMesh* BodyMesh = LoadPart<UStaticMesh>(BodyPath);
	UStaticMesh* HatchMesh = LoadPart<UStaticMesh>(HatchPath);
	if (!BodyMesh || !HatchMesh)
	{
		return false;
	}
	ReadSettings();
	PlanDescent();
	VoxelWorld = InWorld;
	Landing = InLanding;
	Landing.AddToTranslation(FVector(0.0, 0.0, -Settings.SinkCm));
	SetActorLocationAndRotation(Landing.GetLocation() + FVector(0.0, 0.0, Settings.StartHeightCm), Landing.GetRotation());

	Body->SetStaticMesh(BodyMesh);
	Hatch->SetStaticMesh(HatchMesh);
	Hatch->SetRelativeLocation(SocketOr(TEXT("Hatch"), FVector(98.6, 0.0, 153.0)));
	Body->PrestreamTextures(30.0f, true);
	Hatch->PrestreamTextures(30.0f, true);

	SeatEye = SocketOr(TEXT("SeatCamera"), FVector(-20.0, 0.0, 190.0));
	const FVector Sill = SocketOr(TEXT("DoorSill"), FVector(65.0, 0.0, 70.0));
	DoorEye = FVector(Sill.X + 30.0, Sill.Y, SeatEye.Z);
	ExitGround = SocketOr(TEXT("ExitPoint"), FVector(220.0, 0.0, 0.0));

	if (UStaticMesh* SmokeMesh = LoadPart<UStaticMesh>(SmokePath))
	{
		Smoke->SetStaticMesh(SmokeMesh);
		Smoke->SetRelativeLocation(SocketOr(TEXT("ThrusterSmoke"), FVector::ZeroVector));
		SmokeMaterial = Smoke->CreateDynamicMaterialInstance(0);
		if (!SmokeMaterial)
		{
			AstrosolLogFailure(TEXT("AstrosolDropPod smoke"), TEXT("AAstrosolDropPod::Assemble"), TEXT("Smoke material could not be made dynamic, so the smoke stays off"));
		}
	}

	SetupLight(CabinLight, SocketOr(TEXT("InteriorLight"), FVector(10.0, 0.0, 275.0)), Settings.LightColor, Settings.LightCd);
	SetupLight(AlarmLight, AlarmMount, Settings.AlarmColor, 0.0f);
	SetupLocker();
	BuildStreaks();
	BuildScreens();
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->LoadPodSounds();
	}
	HoldGroundCollision();
	return true;
}

void AAstrosolDropPod::SetupLocker()
{
	const FAstrosolInventorySettings Cfg = FAstrosolInventorySettings::Load();
	Locker->Setup(Cfg.LockerName, Cfg.LockerSlots, TEXT("drop_pod_locker"));
	LockerReachCm = Cfg.ReachCm;
	LockerAimMarginCm = Cfg.AimMarginCm;
	LockerCheckSeconds = Cfg.CheckSeconds;
	bLockerFromSeat = Cfg.bLockerFromSeat;
	LockerPromptText = Cfg.LockerPrompt.Replace(TEXT("{key}"), *FAstrosolInventorySettings::KeyLabel(AstrosolGameConfig::GetBind(TEXT("interact"), EKeys::E)));
	const FVector Front = SocketOr(TEXT("SupplyLocker"), FVector(-13.7, -64.6, 134.0));
	// The locker door faces the middle of the cabin.
	LockerFrame = FTransform((-Front).GetSafeNormal2D().Rotation(), Front);
}

bool AAstrosolDropPod::IsLookingAtLocker() const
{
	using namespace AstrosolDropPod;
	const bool bSeated = Phase == EPhase::Seated && bLockerFromSeat;
	if (!bSeated && Phase != EPhase::Done)
	{
		return false;
	}
	const AAstrosolCharacter* Player = Rider.Get();
	const UCameraComponent* Camera = Player ? Player->GetFirstPersonCamera() : nullptr;
	if (!Camera || Player->IsFallDamageLocked())
	{
		return false;
	}
	const FTransform& Pod = GetActorTransform();
	const FVector Eye = Pod.InverseTransformPosition(Camera->GetComponentLocation());
	if (FVector::DistSquared(Eye, LockerFrame.GetLocation()) > FMath::Square(LockerReachCm + 60.0f))
	{
		return false;
	}
	const FVector Look = Pod.InverseTransformVectorNoScale(Camera->GetForwardVector());
	const FVector Margin(LockerAimMarginCm);
	const FBox Box(LockerMin - Margin, LockerMax + Margin);
	const double Along = RayToBox(Box, LockerFrame.InverseTransformPosition(Eye), LockerFrame.InverseTransformVectorNoScale(Look));
	if (Along < 0.0 || Along > LockerReachCm)
	{
		return false;
	}
	if (bSeated)
	{
		return !IsLookingAtEject();
	}
	if (!SeesThroughDoor(Eye, Eye + Look * Along))
	{
		return false;
	}
	// Terrain can stand in the way. The pod and its loose hatch are skipped, so a hatch
	// that lands in front of the doorway cannot lock the supplies away.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolLockerLook), false, Player);
	Params.AddIgnoredActor(this);
	const FVector Start = Camera->GetComponentLocation();
	return !GetWorld()->LineTraceTestByChannel(Start, Start + Camera->GetForwardVector() * Along, ECC_Visibility, Params);
}

void AAstrosolDropPod::UpdateLockerPrompt()
{
	const AAstrosolCharacter* Player = Rider.Get();
	ShowLockerPrompt(Player && !Player->IsInventoryOpen() && !Player->IsCheatMenuOpen() && IsLookingAtLocker());
}

void AAstrosolDropPod::ShowLockerPrompt(bool bShow)
{
	if (bShow == bLockerPromptShown)
	{
		return;
	}
	bLockerPromptShown = bShow;
	const AAstrosolCharacter* Player = Rider.Get();
	if (UAstrosolHudWidget* Hud = Player ? Player->GetHudWidget() : nullptr)
	{
		if (bShow || !bPromptShown)
		{
			Hud->SetInteractPrompt(bShow ? LockerPromptText : FString());
		}
	}
	else if (bShow)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod locker prompt"), TEXT("AAstrosolDropPod::ShowLockerPrompt"), TEXT("The HUD is missing, so the locker prompt cannot show"));
	}
}

void AAstrosolDropPod::BuildStreaks()
{
	using namespace AstrosolDropPod;
	const int32 Count = Settings.StreakCount + Settings.WispCount;
	if (Count <= 0)
	{
		return;
	}
	UMaterialInterface* Material = LoadPart<UMaterialInterface>(StreakPath);
	if (!Material)
	{
		return;
	}

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	Vertices.Reserve(Count * 4);
	Triangles.Reserve(Count * 6);
	const FVector2D Corners[4] = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) };
	FRandomStream Random(AstrosolGameConfig::GetWorldSeed());

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const bool bWisp = Index >= Settings.StreakCount;
		// Favor the front window, where the rider looks most.
		const float Spread = Random.FRandRange(-1.0f, 1.0f);
		const float Angle = FMath::DegreesToRadians(StreakArcDeg) * FMath::Sign(Spread) * FMath::Pow(FMath::Abs(Spread), 1.3f);
		const float Inner = bWisp ? StreakInnerCm + 60.0f : StreakInnerCm;
		const float Radius = FMath::Lerp(Inner, StreakOuterCm, FMath::Square(Random.FRand()));
		const FVector Center(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), SeatEye.Z);
		const FColor Seed(
			static_cast<uint8>(Random.RandRange(0, 255)),
			static_cast<uint8>(Random.RandRange(0, 255)),
			static_cast<uint8>(Random.RandRange(0, 255)),
			bWisp ? 255 : 0);
		const int32 Base = Vertices.Num();
		for (const FVector2D& Corner : Corners)
		{
			Vertices.Add(Center);
			Normals.Add(-Center.GetSafeNormal2D());
			UVs.Add(Corner);
			Colors.Add(Seed);
			Tangents.Add(FProcMeshTangent(0.0f, 0.0f, 1.0f));
		}
		Triangles.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3 });
	}

	Streaks->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, Colors, Tangents, false);
	// Every vertex starts at eye height and the material moves it up and down.
	Streaks->SetBoundsScale(4.0f);
	Streaks->SetTranslucentSortPriority(StreakSortPriority);
	StreakMaterial = Streaks->CreateDynamicMaterialInstance(0, Material);
	if (!StreakMaterial)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod streaks"), TEXT("AAstrosolDropPod::BuildStreaks"), TEXT("Dust streak material could not be made dynamic"));
		return;
	}
	const FLinearColor Dust = AstrosolGameConfig::GetColor(TEXT("dust_color"), FLinearColor(0.549f, 0.522f, 0.478f, 1.0f));
	const float Brightness = AstrosolGameConfig::GetFloat(TEXT("dust_brightness"), 1.0f) * Settings.DustBrightness;
	StreakMaterial->SetVectorParameterValue(TEXT("DustColor"), FLinearColor(Dust.R, Dust.G, Dust.B, Brightness));
	StreakMaterial->SetVectorParameterValue(TEXT("Shape"), FLinearColor(
		Settings.StreakWidthCm * 0.5f,
		Settings.StreakLengthCm * 0.5f,
		Settings.WispSizeCm * 0.5f,
		Settings.DustOpacity));
}

void AAstrosolDropPod::BuildScreens()
{
	using namespace AstrosolDropPod;
	UMaterialInterface* Base = LoadPart<UMaterialInterface>(ScreenPath);
	if (!Base)
	{
		return;
	}
	const float Brightness = Cfg(TEXT("drop_pod_screen_brightness"), 1.5f, 0.0f, 20.0f);
	const TArray<FVector2D> UVs = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ScreenFaces); ++Index)
	{
		const FScreenFace& Face = ScreenFaces[Index];
		const FVector Center = Face.Center + Face.Normal * ScreenLiftCm;
		TArray<FVector> Vertices;
		for (const FVector2D& UV : UVs)
		{
			Vertices.Add(Center + Face.Right * ((UV.X - 0.5) * Face.Width) + Face.Up * ((0.5 - UV.Y) * Face.Height));
		}
		// Unreal draws the side where the corners run clockwise.
		const bool bFlip = FVector::DotProduct(FVector::CrossProduct(Vertices[1] - Vertices[0], Vertices[2] - Vertices[0]), Face.Normal) > 0.0;
		const TArray<int32> Triangles = bFlip ? TArray<int32>{ 0, 2, 1, 0, 3, 2 } : TArray<int32>{ 0, 1, 2, 0, 2, 3 };
		const TArray<FVector> Normals = { Face.Normal, Face.Normal, Face.Normal, Face.Normal };
		ScreenMesh->CreateMeshSection(Index, Vertices, Triangles, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		ScreenMesh->SetMaterial(Index, Base);

		UAstrosolWristDisplay* Screen = NewObject<UAstrosolWristDisplay>(this);
		if (Screen->AttachPod(Face.Kind, Base, static_cast<float>(Face.Width / Face.Height), Brightness))
		{
			ScreenMesh->SetMaterial(Index, Screen->GetMaterial());
			Screens.Add(Screen);
		}
	}
}

void AAstrosolDropPod::RefreshScreens()
{
	const AAstrosolCharacter* Player = Rider.Get();
	const UAstrosolSurvivalComponent* Survival = Player ? Player->GetSurvival() : nullptr;
	if (!Survival || Screens.Num() == 0)
	{
		return;
	}
	float Speed = 0.0f;
	switch (Phase)
	{
	case EPhase::Falling:
	{
		const float U = FMath::Clamp(PhaseSeconds / Descent.RampSeconds, 0.0f, 1.0f);
		Speed = Descent.FallSpeed * (3.0f * U * U - 2.0f * U * U * U);
		break;
	}
	case EPhase::Braking:
		Speed = FMath::Lerp(Descent.FallSpeed, Descent.SettleSpeed, FMath::Clamp(PhaseSeconds / Descent.BrakeSeconds, 0.0f, 1.0f));
		break;
	case EPhase::Settling:
		Speed = FMath::Lerp(Descent.SettleSpeed, 0.0f, FMath::Clamp(PhaseSeconds / Descent.SettleSeconds, 0.0f, 1.0f));
		break;
	default:
		break;
	}
	FAstrosolPodReadings Readings;
	Readings.AltitudeM = FMath::Max(static_cast<float>(GetActorLocation().Z - Landing.GetLocation().Z) / 100.0f, 0.0f);
	Readings.DescentMs = Speed / 100.0f;
	Readings.GroundCm = Landing.GetLocation() + FVector(0.0, 0.0, Settings.SinkCm);
	Readings.HeadingDeg = static_cast<float>(Landing.Rotator().Yaw);
	Survival->GetOutsideConditions(Readings.OutsideC, Readings.Rads);
	for (UAstrosolWristDisplay* Screen : Screens)
	{
		Screen->SetPodReadings(Readings);
		Screen->SetShown(true, Survival);
		Screen->Refresh(Survival);
	}
}

void AAstrosolDropPod::UpdateScreens(float DeltaSeconds)
{
	if (Screens.Num() == 0)
	{
		return;
	}
	ScreenRefreshSeconds -= DeltaSeconds;
	if (ScreenRefreshSeconds <= 0.0f)
	{
		ScreenRefreshSeconds = AstrosolDropPod::ScreenRefreshStep;
		RefreshScreens();
	}
	// Only the heart wave redraws every frame. The other screens redraw when their readings or map change.
	for (UAstrosolWristDisplay* Screen : Screens)
	{
		Screen->Advance(DeltaSeconds);
	}
}

void AAstrosolDropPod::TurnOffScreens()
{
	for (UAstrosolWristDisplay* Screen : Screens)
	{
		if (Screen)
		{
			// The dark faces stay, so the painted screens underneath stay hidden.
			Screen->GetMaterial()->SetScalarParameterValue(TEXT("Brightness"), 0.0f);
			Screen->Shutdown();
		}
	}
	Screens.Reset();
}

void AAstrosolDropPod::SkipToLanded()
{
	if (Phase != EPhase::Holding && Phase != EPhase::Falling && Phase != EPhase::Braking && Phase != EPhase::Settling)
	{
		return;
	}
	UpdateDust(0.0f, 0.0f);
	SetSmoke(0.0f);
	SetHeight(0.0f);
	EnterPhase(EPhase::Seated);
	Kick(Settings.BumpCm / 8.0f, Settings.BumpCm);
	UpdateShake(0.0f);
	PlayCue(EAstrosolDropPodCue::ThrustersStop);
	PlayCue(EAstrosolDropPodCue::RattleStop);
	PlayCue(EAstrosolDropPodCue::Touchdown);
	GetWorldTimerManager().SetTimer(SmokeTimer, this, &AAstrosolDropPod::TickSmokeFade, AstrosolDropPod::TimerStep, true);
	GetWorldTimerManager().SetTimer(LockerTimer, this, &AAstrosolDropPod::UpdateLockerPrompt, LockerCheckSeconds, true);
}

bool AAstrosolDropPod::HasLeftSeat() const
{
	return Phase == EPhase::Exiting || Phase == EPhase::GettingUp || Phase == EPhase::Done;
}

void AAstrosolDropPod::RestoreLoadedRide(bool bPlayerOutside, bool bHatchGone)
{
	SkipToLanded();
	if (Phase == EPhase::Holding || Phase == EPhase::Falling || Phase == EPhase::Braking || Phase == EPhase::Settling)
	{
		SkipToLanded();
	}
	if (bHatchGone || bPlayerOutside)
	{
		TurnOffScreens();
		ShowPrompt(false);
		PlayCue(EAstrosolDropPodCue::AlarmStop);
		if (AlarmLight)
		{
			AlarmLight->SetIntensity(0.0f);
			AlarmLight->SetVisibility(false);
		}
		if (Hatch)
		{
			Hatch->SetVisibility(false);
			Hatch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		EnterPhase(bPlayerOutside ? EPhase::Done : EPhase::HatchOpen);
	}
	if (bPlayerOutside)
	{
		FinishRide();
	}
}

void AAstrosolDropPod::CaptureSkipTo(bool bBlowHatch)
{
	if (bBlowHatch)
	{
		Settings.ExitDelaySeconds = 30.0f;
		BlowHatch();
		return;
	}
	Settings.LookArcDeg = 360.0f;
	if (APlayerController* PC = Rider.IsValid() ? Cast<APlayerController>(Rider->GetController()) : nullptr)
	{
		PC->PlayerCameraManager->ViewYawMin = 0.0f;
		PC->PlayerCameraManager->ViewYawMax = 359.999f;
	}
	EnterPhase(EPhase::Falling);
	PhaseSeconds = FMath::Min(Descent.RampSeconds, Descent.FallSeconds * 0.5f);
}

FVector AAstrosolDropPod::CaptureScreenPoint(int32 Index) const
{
	return GetActorTransform().TransformPosition(AstrosolDropPod::ScreenFaces[FMath::Clamp(Index, 0, 3)].Center);
}

void AAstrosolDropPod::HoldGroundCollision()
{
	// The rider's own collision box follows them up, so the landing spot keeps its own.
	GroundInvoker = NewObject<UAstrosolMoonInvokerComponent>(this, TEXT("GroundInvoker"));
	if (!GroundInvoker)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod invoker"), TEXT("AAstrosolDropPod::HoldGroundCollision"), TEXT("Could not create the landing collision invoker"));
		return;
	}
	GroundInvoker->bForceNeighborhood = true;
	GroundInvoker->ApplyConfig();
	GroundInvoker->bUseForLOD = false;
	GroundInvoker->bUseForCollisions = true;
	GroundInvoker->bUseForPriorities = false;
	GroundInvoker->bSpawnHold = false;
	GroundInvoker->SetupAttachment(Body);
	GroundInvoker->SetUsingAbsoluteLocation(true);
	GroundInvoker->SetWorldLocation(Landing.GetLocation());
	// Register once, and enable only if registering did not.
	GroundInvoker->RegisterComponent();
	if (!GroundInvoker->IsInvokerEnabled())
	{
		GroundInvoker->EnableInvoker();
	}
}

void AAstrosolDropPod::ReleaseGroundCollision()
{
	if (GroundInvoker)
	{
		GroundInvoker->DestroyComponent();
		GroundInvoker = nullptr;
	}
}

void AAstrosolDropPod::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SmokeTimer);
	GetWorldTimerManager().ClearTimer(HatchTimer);
	GetWorldTimerManager().ClearTimer(LockerTimer);
	TurnOffScreens();
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		Board->StopAllPodSounds();
	}
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		ShowLockerPrompt(false);
		AAstrosolCharacter* Player = Rider.Get();
		if (Player && Player->IsInventoryOpen())
		{
			Player->CloseInventory();
		}
	}
	if (EndPlayReason == EEndPlayReason::Destroyed && Phase != EPhase::Idle && Phase != EPhase::Done)
	{
		if (AAstrosolCharacter* Player = Rider.Get())
		{
			ShowPrompt(false);
			if (Phase != EPhase::GettingUp)
			{
				const float HalfHeight = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				Player->TumbleOutOfDropPod(Landing.TransformPosition(ExitGround) + FVector(0.0, 0.0, HalfHeight + 50.0f), Landing.Rotator());
			}
			Player->UnlockDropPodControls();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AAstrosolDropPod::BeginRide(AAstrosolCharacter* InRider)
{
	if (!InRider)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod rider"), TEXT("AAstrosolDropPod::BeginRide"), TEXT("No rider was given"));
		return;
	}
	Rider = InRider;
	const FRotator Facing(0.0, Landing.Rotator().Yaw, 0.0);
	InRider->SetActorRotation(Facing);
	if (AController* Controller = InRider->GetController())
	{
		Controller->SetControlRotation(Facing);
	}
	if (Settings.LookArcDeg < 360.0f)
	{
		InRider->LimitDropPodLook(static_cast<float>(Facing.Yaw), Settings.LookArcDeg * 0.5f);
	}
	if (UAstrosolSuitComponent* Suit = InRider->GetSuit())
	{
		Suit->SetRidingDropPod(true);
		EyeOffset = Suit->GetEyeOffset();
	}
	PlaceRiderEye(SeatEye);

	APlayerController* PlayerController = Cast<APlayerController>(InRider->GetController());
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		if (Settings.FadeInSeconds > 0.0f)
		{
			PlayerController->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, Settings.FadeInSeconds, FLinearColor::Black);
		}
		else
		{
			PlayerController->PlayerCameraManager->StopCameraFade();
		}
	}

	Streaks->SetVisibility(StreakMaterial != nullptr);
	AlarmLight->SetVisibility(Settings.AlarmCd > 0.0f);
	UpdateDust(0.0f, 1.0f);
	EnterPhase(EPhase::Holding);
	RefreshScreens();
	PlayCue(EAstrosolDropPodCue::AlarmStart);
	PlayCue(EAstrosolDropPodCue::RattleStart);
	SetActorTickEnabled(true);
}

void AAstrosolDropPod::EnterPhase(EPhase Next)
{
	Phase = Next;
	PhaseSeconds = 0.0f;
}

void AAstrosolDropPod::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AAstrosolCharacter* Player = Rider.Get();
	if (!Player)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod rider"), TEXT("AAstrosolDropPod::Tick"), TEXT("The rider is gone, so the opening stops"));
		SetActorLocation(Landing.GetLocation());
		FinishRide();
		return;
	}

	// A loading hitch should not skip part of the opening.
	const float Step = FMath::Min(DeltaSeconds, AstrosolDropPod::MaxStepSeconds);
	PhaseSeconds += Step;
	RideSeconds += Step;
	KickSeconds += Step;
	UpdateAlarm(Step);

	switch (Phase)
	{
	case EPhase::Holding:
		UpdateDust(Step, 1.0f);
		UpdateShake(Settings.RumbleDeg);
		if (PhaseSeconds >= Settings.HoldSeconds)
		{
			if (Descent.FallSeconds > 0.0f)
			{
				EnterPhase(EPhase::Falling);
			}
			else
			{
				StartThrusters();
			}
		}
		break;

	case EPhase::Falling:
	{
		const float Covered = AstrosolDropPod::RampDistance(PhaseSeconds, Descent.FallSpeed, Descent.RampSeconds)
			+ Descent.FallSpeed * FMath::Max(PhaseSeconds - Descent.RampSeconds, 0.0f);
		SetHeight(FMath::Max(Settings.StartHeightCm - Covered, Descent.BrakeHeight));
		UpdateDust(Step, 1.0f);
		UpdateShake(Settings.RumbleDeg);
		if (PhaseSeconds >= Descent.FallSeconds)
		{
			StartThrusters();
		}
		break;
	}

	case EPhase::Braking:
	{
		const float T = FMath::Clamp(PhaseSeconds / Descent.BrakeSeconds, 0.0f, 1.0f);
		SetHeight(Descent.BrakeHeight - AstrosolDropPod::SlowDistance(PhaseSeconds, Descent.FallSpeed, Descent.SettleSpeed, Descent.BrakeSeconds));
		UpdateDust(Step, 1.0f - T);
		UpdateShake(FMath::Lerp(Settings.ThrustShakeDeg, Settings.ThrustShakeDeg * 0.8f, T));
		SetSmoke(FMath::Clamp(PhaseSeconds / 0.5f, 0.0f, 1.0f));
		if (T >= 1.0f)
		{
			UpdateDust(0.0f, 0.0f);
			SetSmoke(1.0f);
			EnterPhase(EPhase::Settling);
			PlayCue(EAstrosolDropPodCue::ThrustersEase);
		}
		break;
	}

	case EPhase::Settling:
	{
		const float T = FMath::Clamp(PhaseSeconds / Descent.SettleSeconds, 0.0f, 1.0f);
		SetHeight(Descent.SettleHeight - AstrosolDropPod::SlowDistance(PhaseSeconds, Descent.SettleSpeed, 0.0f, Descent.SettleSeconds));
		UpdateShake(Settings.ThrustShakeDeg * FMath::Lerp(0.8f, Settings.SettleShake, T));
		if (T >= 1.0f)
		{
			SetHeight(0.0f);
			EnterPhase(EPhase::Seated);
			Kick(Settings.BumpCm / 8.0f, Settings.BumpCm);
			UpdateShake(0.0f);
			PlayCue(EAstrosolDropPodCue::ThrustersStop);
			PlayCue(EAstrosolDropPodCue::RattleStop);
			PlayCue(EAstrosolDropPodCue::Touchdown);
			GetWorldTimerManager().SetTimer(SmokeTimer, this, &AAstrosolDropPod::TickSmokeFade, AstrosolDropPod::TimerStep, true);
			GetWorldTimerManager().SetTimer(LockerTimer, this, &AAstrosolDropPod::UpdateLockerPrompt, LockerCheckSeconds, true);
		}
		break;
	}

	case EPhase::Seated:
		UpdateShake(0.0f);
		ShowPrompt(PhaseSeconds >= Settings.EjectDelaySeconds && !Player->IsCheatMenuOpen() && IsLookingAtEject());
		break;

	case EPhase::HatchOpen:
		UpdateShake(0.0f);
		if (PhaseSeconds >= Settings.ExitDelaySeconds)
		{
			BeginExit();
		}
		break;

	case EPhase::Exiting:
		UpdateExit();
		break;

	case EPhase::GettingUp:
		if (!Player->IsFallDamageLocked() || PhaseSeconds > AstrosolDropPod::MaxGetUpSeconds)
		{
			FinishRide();
		}
		break;

	default:
		SetActorTickEnabled(false);
		break;
	}
	UpdateScreens(Step);
}

void AAstrosolDropPod::UpdateDust(float DeltaSeconds, float Amount)
{
	if (!StreakMaterial)
	{
		return;
	}
	if (Amount <= 0.0f)
	{
		Streaks->SetVisibility(false);
		Streaks->ClearAllMeshSections();
		StreakMaterial = nullptr;
		return;
	}
	const float Speed = Amount * Amount;
	DustTravelCm += Settings.DustSpeedCm * Speed * DeltaSeconds;
	const float Fade = FMath::Clamp(Amount * 2.0f, 0.0f, 1.0f);
	StreakMaterial->SetVectorParameterValue(TEXT("Motion"), FLinearColor(DustTravelCm, Speed, Fade, AstrosolDropPod::StreakHalfSpanCm));
}

void AAstrosolDropPod::UpdateAlarm(float DeltaSeconds)
{
	if (Phase == EPhase::GettingUp)
	{
		AlarmFade = FMath::Max(AlarmFade - DeltaSeconds, 0.0f);
	}
	const float Wave = 0.5f - 0.5f * FMath::Cos(UE_TWO_PI * RideSeconds / Settings.AlarmPeriodSeconds);
	AlarmLight->SetIntensity(Settings.AlarmCd * Wave * Wave * AlarmFade);
}

void AAstrosolDropPod::Kick(float Strength, float BumpCm)
{
	KickSeconds = 0.0f;
	KickStrength = Strength;
	KickBumpCm = BumpCm;
}

void AAstrosolDropPod::UpdateShake(float Strength)
{
	AAstrosolCharacter* Player = Rider.Get();
	UAstrosolSuitComponent* Suit = Player ? Player->GetSuit() : nullptr;
	if (!Suit)
	{
		return;
	}
	const float Decay = KickSeconds < 1.5f ? KickStrength * FMath::Exp(-KickSeconds * 6.0f) : 0.0f;
	const float Wave = KickSeconds < 1.5f ? FMath::Exp(-KickSeconds * 6.0f) * FMath::Sin(KickSeconds * 22.0f) : 0.0f;
	const float Bump = KickStrength * Wave;
	const float T = RideSeconds * 14.0f;
	const float Amount = Strength + Decay * 1.5f;
	Suit->SetRideShake(FRotator(
		FMath::PerlinNoise1D(T) * Amount * 1.6f - Bump * 2.0f,
		FMath::PerlinNoise1D(T + 37.3f) * Amount * 1.6f,
		FMath::PerlinNoise1D(T * 0.7f + 91.1f) * Amount * 1.2f));
	PlaceRiderEye(SeatEye - FVector(0.0, 0.0, KickBumpCm * Wave));
}

void AAstrosolDropPod::PlaceRiderEye(const FVector& LocalEye)
{
	AAstrosolCharacter* Player = Rider.Get();
	if (!Player)
	{
		return;
	}
	const FVector Eye = GetActorTransform().TransformPosition(LocalEye);
	Player->SetActorLocation(Eye - Player->GetActorQuat().RotateVector(EyeOffset), false, nullptr, ETeleportType::TeleportPhysics);
}

bool AAstrosolDropPod::IsLookingAtEject() const
{
	const AAstrosolCharacter* Player = Rider.Get();
	const UCameraComponent* Camera = Player ? Player->GetFirstPersonCamera() : nullptr;
	if (!Camera)
	{
		return false;
	}
	const FVector ToButton = GetActorTransform().TransformPosition(AstrosolDropPod::EjectButton) - Camera->GetComponentLocation();
	const FVector Look = Camera->GetForwardVector();
	const double Along = FVector::DotProduct(ToButton, Look);
	return Along > 0.0 && (ToButton - Look * Along).Size() <= Settings.EjectAimCm;
}

void AAstrosolDropPod::ShowPrompt(bool bShow)
{
	if (bShow == bPromptShown)
	{
		return;
	}
	const AAstrosolCharacter* Player = Rider.Get();
	UAstrosolHudWidget* Hud = Player ? Player->GetHudWidget() : nullptr;
	if (!Hud)
	{
		if (bShow)
		{
			bPromptShown = true;
			AstrosolLogFailure(TEXT("AstrosolDropPod prompt"), TEXT("AAstrosolDropPod::ShowPrompt"), TEXT("The HUD is missing, so the eject prompt cannot show"));
		}
		else
		{
			bPromptShown = false;
		}
		return;
	}
	bPromptShown = bShow;
	Hud->SetInteractPrompt(bShow ? PromptText : (bLockerPromptShown ? LockerPromptText : FString()));
}

void AAstrosolDropPod::TryEject()
{
	if (Phase == EPhase::Seated && PhaseSeconds >= Settings.EjectDelaySeconds && IsLookingAtEject())
	{
		BlowHatch();
	}
}

void AAstrosolDropPod::BlowHatch()
{
	TurnOffScreens();
	ShowPrompt(false);
	EnterPhase(EPhase::HatchOpen);
	PlayCue(EAstrosolDropPodCue::HatchBlast);
	// With the cabin air gone, the alarm can no longer be heard.
	PlayCue(EAstrosolDropPodCue::AlarmStop);
	Kick(0.4f, 3.0f);

	const FTransform Frame = GetActorTransform();
	Hatch->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	// Start just clear of the door frame so the frame cannot catch it.
	Hatch->AddWorldOffset(Frame.GetUnitAxis(EAxis::X) * 15.0, false, nullptr, ETeleportType::TeleportPhysics);
	Hatch->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	Hatch->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Hatch->SetMassOverrideInKg(NAME_None, 60.0f, true);
	Hatch->SetUseCCD(true);
	Hatch->SetLinearDamping(0.05f);
	Hatch->SetAngularDamping(0.8f);
	Hatch->SetSimulatePhysics(true);
	if (!Hatch->IsSimulatingPhysics())
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod hatch"), TEXT("AAstrosolDropPod::BlowHatch"), TEXT("The hatch could not simulate physics, so it is placed on the ground"));
		Hatch->SetWorldLocation(Frame.TransformPosition(FVector(450.0, 0.0, -100000.0)));
		RestHatch();
		return;
	}
	const float LaunchScale = AstrosolDropPod::HatchLaunchScale(AstrosolDropPod::ReadGravityMs2(GetWorld()));
	Hatch->SetPhysicsLinearVelocity(Frame.TransformVectorNoScale(Settings.HatchVelocityCm) * LaunchScale);
	// Turning about +Y tips the top of the hatch outward.
	Hatch->SetPhysicsAngularVelocityInDegrees(Frame.TransformVectorNoScale(FVector(Settings.HatchSpinDeg * 0.2f, Settings.HatchSpinDeg, Settings.HatchSpinDeg * 0.25f)) * LaunchScale);
	HatchSeconds = 0.0f;
	GetWorldTimerManager().SetTimer(HatchTimer, this, &AAstrosolDropPod::WatchHatch, AstrosolDropPod::TimerStep, true);
}

void AAstrosolDropPod::WatchHatch()
{
	HatchSeconds += AstrosolDropPod::TimerStep;
	const float TimeScale = AstrosolDropPod::HatchTimeScale(AstrosolDropPod::ReadGravityMs2(GetWorld()));
	const bool bLost = Hatch->GetComponentLocation().Z < Landing.GetLocation().Z - AstrosolDropPod::HatchLostBelowCm;
	const bool bStill = HatchSeconds > AstrosolDropPod::HatchStillAfterSeconds * TimeScale
		&& (!Hatch->IsAnyRigidBodyAwake()
			|| (Hatch->GetPhysicsLinearVelocity().Size() < 3.0 && Hatch->GetPhysicsAngularVelocityInDegrees().Size() < 5.0));
	if (bLost || bStill || HatchSeconds >= AstrosolDropPod::HatchRestLimitSeconds * TimeScale)
	{
		RestHatch();
	}
}

void AAstrosolDropPod::RestHatch()
{
	GetWorldTimerManager().ClearTimer(HatchTimer);
	Hatch->SetSimulatePhysics(false);
	if (Hatch->GetComponentLocation().Z < Landing.GetLocation().Z - AstrosolDropPod::HatchLostBelowCm)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod hatch"), TEXT("AAstrosolDropPod::RestHatch"), TEXT("The hatch fell through the ground and was laid back on the surface"));
		const double Side = Settings.HatchVelocityCm.Y < 0.0 ? -1.0 : 1.0;
		FVector Spot = Landing.TransformPosition(FVector(420.0, 130.0 * Side, 0.0));
		double GroundZ = Spot.Z;
		TraceGround(Spot, GroundZ);
		Spot.Z = GroundZ + 22.0;
		Hatch->SetWorldLocationAndRotation(Spot, FRotator(-90.0, Landing.Rotator().Yaw + 20.0, 0.0));
	}
	// Held in place from here on, so it stays put when terrain collision unloads.
	Hatch->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
}

bool AAstrosolDropPod::TraceGround(const FVector& Near, double& OutZ) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AstrosolDropPodGround), false, this);
	if (AAstrosolCharacter* Player = Rider.Get())
	{
		Params.AddIgnoredActor(Player);
	}
	if (UAstrosolRockField* Rocks = UAstrosolRockField::Get(this))
	{
		if (AActor* RockActor = Rocks->GetRockActor())
		{
			Params.AddIgnoredActor(RockActor);
		}
	}
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Near + FVector(0, 0, 600), Near - FVector(0, 0, 1500), ECC_WorldStatic, Params))
	{
		OutZ = Hit.ImpactPoint.Z;
		return true;
	}
	return false;
}

void AAstrosolDropPod::BeginExit()
{
	AAstrosolCharacter* Player = Rider.Get();
	if (!Player)
	{
		return;
	}
	EnterPhase(EPhase::Exiting);
	// The clip covers the whole exit. Its main hit sits 1.2 s in, where the default carry lands.
	PlayCue(EAstrosolDropPodCue::Fall);
	Player->SetDropPodLookLocked(true);
	if (UAstrosolSuitComponent* Suit = Player->GetSuit())
	{
		Suit->SetRideShake(FRotator::ZeroRotator);
	}
	ExitLookStart = Player->GetControlRotation().Quaternion();

	// Step aside if the hatch stopped where the player would land.
	const FVector HatchLocal = Landing.InverseTransformPosition(Hatch->GetComponentLocation());
	if (FVector::Dist2D(HatchLocal, ExitGround) < AstrosolDropPod::HatchClearCm)
	{
		const double Away = HatchLocal.Y >= ExitGround.Y ? -1.0 : 1.0;
		ExitGround.Y = HatchLocal.Y + Away * AstrosolDropPod::HatchClearCm;
		ExitGround.Y = FMath::Clamp(ExitGround.Y, -150.0, 150.0);
	}

	FVector Ground = Landing.TransformPosition(ExitGround);
	double GroundZ = 0.0;
	if (TraceGround(Ground, GroundZ))
	{
		Ground.Z = GroundZ;
	}
	else
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod exit ground"), TEXT("AAstrosolDropPod::BeginExit"), TEXT("No terrain collision outside the hatch; using the pod's ground height"));
		Ground.Z += Settings.SinkCm;
	}
	ExitGround = Landing.InverseTransformPosition(Ground);
	const float HalfHeight = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	ExitEye = ExitGround + FVector(0.0, 0.0, HalfHeight + 3.0f + EyeOffset.Z);
}

void AAstrosolDropPod::UpdateExit()
{
	AAstrosolCharacter* Player = Rider.Get();
	if (!Player)
	{
		return;
	}
	const float T = FMath::Clamp(PhaseSeconds / Settings.ExitSeconds, 0.0f, 1.0f);
	constexpr float AtDoor = 0.55f;
	FVector Eye;
	if (T < AtDoor)
	{
		// Accelerate from the seat to the doorway.
		const float U = T / AtDoor;
		Eye = FMath::Lerp(SeatEye, DoorEye, U * (0.4f + 0.6f * U));
	}
	else
	{
		// Stumble out and drop to the ground.
		const float U = (T - AtDoor) / (1.0f - AtDoor);
		Eye = FMath::Lerp(DoorEye, ExitEye, static_cast<double>(U));
		Eye.Z = FMath::Lerp(DoorEye.Z, ExitEye.Z, static_cast<double>(U * U));
	}

	if (AController* Controller = Player->GetController())
	{
		const FQuat Out = FRotator(0.0, Landing.Rotator().Yaw, 0.0).Quaternion();
		const FRotator Look = FQuat::Slerp(ExitLookStart, Out, AstrosolDropPod::Ease(T / AtDoor)).Rotator();
		Controller->SetControlRotation(Look);
		Player->SetActorRotation(FRotator(0.0, Look.Yaw, 0.0));
	}
	PlaceRiderEye(Eye);
	if (T >= AtDoor && !Player->IsFallDamageLocked())
	{
		Player->StartDropPodTumble(FMath::Max(Settings.ExitSeconds - PhaseSeconds, 0.0f));
	}
	if (T >= 1.0f)
	{
		FinishExit();
	}
}

void AAstrosolDropPod::FinishExit()
{
	AAstrosolCharacter* Player = Rider.Get();
	if (!Player)
	{
		return;
	}
	EnterPhase(EPhase::GettingUp);
	Player->TumbleOutOfDropPod(Player->GetActorLocation(), FRotator(0.0, Landing.Rotator().Yaw, 0.0));
}

void AAstrosolDropPod::FinishRide()
{
	TurnOffScreens();
	ShowPrompt(false);
	EnterPhase(EPhase::Done);
	// Covers an opening that ended early. Loops already fading keep their fade.
	PlayCue(EAstrosolDropPodCue::ThrustersStop);
	PlayCue(EAstrosolDropPodCue::RattleStop);
	PlayCue(EAstrosolDropPodCue::AlarmStop);
	AlarmLight->SetIntensity(0.0f);
	AlarmLight->SetVisibility(false);
	UpdateDust(0.0f, 0.0f);
	if (GetWorldTimerManager().IsTimerActive(HatchTimer))
	{
		RestHatch();
	}
	ReleaseGroundCollision();
	if (AAstrosolCharacter* Player = Rider.Get())
	{
		Player->UnlockDropPodControls();
	}
	SetActorTickEnabled(false);
}

void AAstrosolDropPod::SetSmoke(float Opacity)
{
	if (!SmokeMaterial)
	{
		return;
	}
	SmokeMaterial->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	Smoke->SetVisibility(Opacity > 0.0f);
}

void AAstrosolDropPod::TickSmokeFade()
{
	SmokeSeconds += AstrosolDropPod::TimerStep;
	const float Left = Settings.SmokeFadeSeconds > 0.0f ? 1.0f - SmokeSeconds / Settings.SmokeFadeSeconds : 0.0f;
	SetSmoke(FMath::Max(Left, 0.0f));
	if (Left <= 0.0f)
	{
		GetWorldTimerManager().ClearTimer(SmokeTimer);
		Smoke->DestroyComponent();
		Smoke = nullptr;
		SmokeMaterial = nullptr;
	}
}

void AAstrosolDropPod::PlayCue(EAstrosolDropPodCue Cue)
{
	using namespace AstrosolDropPod;
	UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this);
	if (!Board)
	{
		AstrosolLogFailure(TEXT("AstrosolDropPod sound"), TEXT("AAstrosolDropPod::PlayCue"), TEXT("The sound board is missing, so the drop pod is silent"));
		return;
	}
	switch (Cue)
	{
	case EAstrosolDropPodCue::AlarmStart:     Board->StartPodSound(EAstrosolPodSound::Alarm); break;
	case EAstrosolDropPodCue::AlarmStop:      Board->StopPodSound(EAstrosolPodSound::Alarm, AlarmSoundFade); break;
	case EAstrosolDropPodCue::RattleStart:    Board->StartPodSound(EAstrosolPodSound::Rattle, Settings.FadeInSeconds); break;
	case EAstrosolDropPodCue::RattleStop:     Board->StopPodSound(EAstrosolPodSound::Rattle, RattleSoundFade); break;
	case EAstrosolDropPodCue::ThrustersStart: Board->StartPodSound(EAstrosolPodSound::Thrusters, ThrusterSoundIn); break;
	case EAstrosolDropPodCue::ThrustersEase:
		Board->EasePodSound(EAstrosolPodSound::Thrusters, Settings.SettleSound, Descent.SettleSeconds);
		Board->EasePodSound(EAstrosolPodSound::Rattle, Settings.SettleSound, Descent.SettleSeconds);
		break;
	case EAstrosolDropPodCue::ThrustersStop:  Board->StopPodSound(EAstrosolPodSound::Thrusters, ThrusterSoundFade); break;
	case EAstrosolDropPodCue::Touchdown:      Board->StartPodSound(EAstrosolPodSound::Touchdown); break;
	case EAstrosolDropPodCue::HatchBlast:     Board->StartPodSound(EAstrosolPodSound::HatchBlast); break;
	case EAstrosolDropPodCue::Fall:           Board->StartPodSound(EAstrosolPodSound::Fall); break;
	}
}
