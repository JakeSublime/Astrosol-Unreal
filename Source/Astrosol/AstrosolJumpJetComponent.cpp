#include "AstrosolJumpJetComponent.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolEquipmentDefinition.h"
#include "AstrosolGameConfig.h"
#include "AstrosolHudWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolSoundBoard.h"
#include "AstrosolDevFlags.h"
#include "AstrosolSurvivalComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace AstrosolJumpJet
{
	constexpr float IdleStepSeconds = 0.25f;
	constexpr float DefaultRechargeRate = 0.25f;
	constexpr float DefaultUnlockShare = 0.5f;
	constexpr float DefaultAirControl = 0.6f;
	constexpr float DefaultSteerAirControl = 0.35f;
	constexpr float FallbackThrust = 9.0f;
	constexpr float FallbackClimbMs = 4.0f;
	constexpr float FallbackTankSeconds = 60.0f;
	const TCHAR* const SurvivalSuitKey = TEXT("astrosol:survival_suit");

	float FiniteOr(float Value, float Fallback, const TCHAR* Record, const TCHAR* Where)
	{
		if (!FMath::IsFinite(Value))
		{
			AstrosolLogFailure(Record, Where, FString::Printf(TEXT("Value %.3f is not finite; using %.3f"), Value, Fallback));
			return Fallback;
		}
		return Value;
	}
}

UAstrosolJumpJetComponent::UAstrosolJumpJetComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

AAstrosolCharacter* UAstrosolJumpJetComponent::GetAstrosolCharacter() const
{
	return Cast<AAstrosolCharacter>(GetOwner());
}

void UAstrosolJumpJetComponent::BeginPlay()
{
	Super::BeginPlay();
	ReadConfig();
	bOn = AstrosolGameConfig::GetInt(TEXT("jet_starts_on"), 0) != 0;
	Stamina = 1.0f;
	bLockedOut = false;
	bFiring = false;
	bJumpHeld = false;
	bNeedNewPress = false;
	bWaitForApex = false;

	AAstrosolCharacter* Character = GetAstrosolCharacter();
	if (!Character)
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet owner"),
			TEXT("UAstrosolJumpJetComponent::BeginPlay"),
			TEXT("Jump jet has no Astrosol character owner"));
		return;
	}

	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		Movement->AddTickPrerequisiteComponent(this);
		Movement->AirControl = 0.0f;
		bAirborne = Movement->IsFalling();
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet movement"),
			TEXT("UAstrosolJumpJetComponent::BeginPlay"),
			TEXT("Character movement is missing, so the jet cannot tick before gravity"));
	}

	ResolveSuit();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			IdleTimer,
			this,
			&UAstrosolJumpJetComponent::StepIdle,
			AstrosolJumpJet::IdleStepSeconds,
			true);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet timer"),
			TEXT("UAstrosolJumpJetComponent::BeginPlay"),
			TEXT("Jump jet has no world for its idle refill timer"));
	}

	UpdateActivity();
	PushGauge();
}

void UAstrosolJumpJetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bOn = false;
	StopFiring();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IdleTimer);
	}
	if (AAstrosolCharacter* Character = GetAstrosolCharacter())
	{
		if (UAstrosolHudWidget* Hud = Character->GetHudWidget())
		{
			Hud->SetJumpJetGauge(false, Stamina, bLockedOut, 0.0f);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UAstrosolJumpJetComponent::ReadConfig()
{
	RechargeRate = AstrosolJumpJet::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("jet_recharge_rate"), AstrosolJumpJet::DefaultRechargeRate),
		AstrosolJumpJet::DefaultRechargeRate,
		TEXT("AstrosolJumpJet recharge"),
		TEXT("UAstrosolJumpJetComponent::ReadConfig"));
	RechargeRate = FMath::Max(RechargeRate, 0.0f);

	UnlockShare = AstrosolJumpJet::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("jet_unlock_share"), AstrosolJumpJet::DefaultUnlockShare),
		AstrosolJumpJet::DefaultUnlockShare,
		TEXT("AstrosolJumpJet unlock"),
		TEXT("UAstrosolJumpJetComponent::ReadConfig"));
	UnlockShare = FMath::Clamp(UnlockShare, 0.0f, 1.0f);

	JetAirControl = AstrosolJumpJet::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("jet_air_control"), AstrosolJumpJet::DefaultAirControl),
		AstrosolJumpJet::DefaultAirControl,
		TEXT("AstrosolJumpJet air control"),
		TEXT("UAstrosolJumpJetComponent::ReadConfig"));
	JetAirControl = FMath::Clamp(JetAirControl, 0.0f, 1.0f);

	SteerAirControl = FMath::Clamp(AstrosolJumpJet::FiniteOr(
		AstrosolGameConfig::GetFloat(TEXT("jet_steer_air_control"), AstrosolJumpJet::DefaultSteerAirControl),
		AstrosolJumpJet::DefaultSteerAirControl,
		TEXT("AstrosolJumpJet steer control"),
		TEXT("UAstrosolJumpJetComponent::ReadConfig")), 0.0f, 1.0f);
}

void UAstrosolJumpJetComponent::ResolveSuit()
{
	AAstrosolCharacter* Character = GetAstrosolCharacter();
	if (!Character)
	{
		return;
	}

	EAstrosolItemId SuitId = EAstrosolItemId::None;
	if (const UAstrosolInventoryComponent* Inventory = Character->GetInventory())
	{
		SuitId = Inventory->GetSuitSlot();
	}

	UAstrosolContentRegistry* Registry = UAstrosolContentRegistry::Get();
	if (!Registry)
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet content"),
			TEXT("UAstrosolJumpJetComponent::ResolveSuit"),
			TEXT("Content registry is missing, so the worn suit cannot be read"));
		bHasJet = false;
		return;
	}

	FName SuitKey = AstrosolJumpJet::SurvivalSuitKey;
	if (SuitId != EAstrosolItemId::None)
	{
		const FName WornKey = Registry->KeyForItemId(SuitId);
		if (!WornKey.IsNone())
		{
			SuitKey = WornKey;
		}
	}

	const UAstrosolEquipmentDefinition* Suit = Registry->FindEquipment(SuitKey);
	if (!Suit && SuitKey != FName(AstrosolJumpJet::SurvivalSuitKey))
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet suit"),
			TEXT("UAstrosolJumpJetComponent::ResolveSuit"),
			FString::Printf(TEXT("No equipment definition for %s; falling back to astrosol:survival_suit"), *SuitKey.ToString()));
		Suit = Registry->FindEquipment(AstrosolJumpJet::SurvivalSuitKey);
	}
	if (!Suit)
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet suit"),
			TEXT("UAstrosolJumpJetComponent::ResolveSuit"),
			TEXT("astrosol:survival_suit is missing, so the jump jet has no suit values"));
		bHasJet = false;
		JetBurnSeconds = 0.0f;
		return;
	}

	JetBurnSeconds = AstrosolJumpJet::FiniteOr(Suit->JetBurnSeconds, 0.0f, TEXT("AstrosolJumpJet burn"), TEXT("UAstrosolJumpJetComponent::ResolveSuit"));
	JetThrust = AstrosolJumpJet::FiniteOr(Suit->JetThrust, AstrosolJumpJet::FallbackThrust, TEXT("AstrosolJumpJet thrust"), TEXT("UAstrosolJumpJetComponent::ResolveSuit"));
	JetMaxClimbSpeed = AstrosolJumpJet::FiniteOr(Suit->JetMaxClimbSpeed, AstrosolJumpJet::FallbackClimbMs, TEXT("AstrosolJumpJet climb"), TEXT("UAstrosolJumpJetComponent::ResolveSuit"));
	HydrogenTankSeconds = AstrosolJumpJet::FiniteOr(Suit->HydrogenTankSeconds, AstrosolJumpJet::FallbackTankSeconds, TEXT("AstrosolJumpJet tank"), TEXT("UAstrosolJumpJetComponent::ResolveSuit"));
	if (JetBurnSeconds < 0.0f)
	{
		JetBurnSeconds = 0.0f;
	}
	bHasJet = JetBurnSeconds > 0.0f;

	if (UAstrosolSurvivalComponent* Survival = Character->GetSurvival())
	{
		Survival->SetHydrogenCapacitySeconds(FMath::Max(HydrogenTankSeconds, 0.0f));
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet survival"),
			TEXT("UAstrosolJumpJetComponent::ResolveSuit"),
			TEXT("Survival component is missing, so hydrogen capacity cannot be set"));
	}

	if (!bHasJet)
	{
		if (bOn)
		{
			bOn = false;
		}
		StopFiring();
	}
}

void UAstrosolJumpJetComponent::Toggle()
{
	ResolveSuit();
	if (!HasJet())
	{
		bOn = false;
		StopFiring();
		UpdateActivity();
		PushGauge();
		return;
	}

	bOn = !bOn;
	if (!bOn)
	{
		StopFiring();
		bWaitForApex = false;
	}
	else if (bJumpHeld && bAirborne)
	{
		// Toggled on midair while jump is already held: wait for a new press, or for the apex if still rising.
		AAstrosolCharacter* Character = GetAstrosolCharacter();
		const float VelocityZ = Character ? Character->GetVelocity().Z : 0.0f;
		bWaitForApex = VelocityZ > 0.0f;
		bNeedNewPress = VelocityZ <= 0.0f;
	}

	UpdateActivity();
	PushGauge();
}

bool UAstrosolJumpJetComponent::CanFireNow() const
{
	AAstrosolCharacter* Character = GetAstrosolCharacter();
	const bool bUnlimited = AstrosolDevFlags::UnlimitedJet();
	if (!Character || !bOn || !HasJet() || !bAirborne || bNeedNewPress)
	{
		return false;
	}
	if (!bUnlimited && (bLockedOut || Stamina <= 0.0f))
	{
		return false;
	}
	return Character->CanUseJumpJet();
}

void UAstrosolJumpJetComponent::JumpPressed(bool bInAirborne)
{
	ResolveSuit();
	bJumpHeld = true;
	bAirborne = bInAirborne;
	bNeedNewPress = false;

	if (!AstrosolDevFlags::UnlimitedJet() && (bLockedOut || Stamina <= 0.0f))
	{
		bNeedNewPress = true;
		bWaitForApex = false;
		UpdateActivity();
		return;
	}

	if (bInAirborne)
	{
		bWaitForApex = false;
		TryStartFiring();
	}
	else
	{
		bWaitForApex = bOn && HasJet();
	}
	UpdateActivity();
}

void UAstrosolJumpJetComponent::JumpReleased()
{
	bJumpHeld = false;
	bWaitForApex = false;
	bNeedNewPress = false;
	StopFiring();
	UpdateActivity();
	PushGauge();
}

void UAstrosolJumpJetComponent::NotifyAirborne(bool bInAirborne)
{
	bAirborne = bInAirborne;
	if (!bAirborne)
	{
		bWaitForApex = false;
		StopFiring();
	}
	UpdateActivity();
	PushGauge();
}

void UAstrosolJumpJetComponent::TryStartFiring()
{
	if (CanFireNow() && bJumpHeld)
	{
		StartFiring();
	}
}

void UAstrosolJumpJetComponent::StartFiring()
{
	if (bFiring)
	{
		return;
	}
	AAstrosolCharacter* Character = GetAstrosolCharacter();
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		AstrosolLogFailure(
			TEXT("AstrosolJumpJet fire"),
			TEXT("UAstrosolJumpJetComponent::StartFiring"),
			TEXT("Character movement is missing, so the jet cannot fire"));
		return;
	}

	Movement->AirControl = JetAirControl;
	bFiring = true;
	SetComponentTickEnabled(true);
}

void UAstrosolJumpJetComponent::StopFiring()
{
	bFiring = false;
	UpdateSteering();
}

void UAstrosolJumpJetComponent::SetJetSound(uint8 Mode)
{
	if (Mode == JetSoundMode)
	{
		return;
	}
	JetSoundMode = Mode;
	if (UAstrosolSoundBoard* Board = UAstrosolSoundBoard::Get(this))
	{
		const float SteerShare = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("jump_jet_steer_share"), 0.2f), 0.0f, 1.0f);
		Board->SetJumpJetSound(Mode == 1 ? 1.0f : (Mode == 2 ? SteerShare : 0.0f));
	}
}

void UAstrosolJumpJetComponent::UpdateSteering()
{
	bSteering = false;
	AAstrosolCharacter* Character = GetAstrosolCharacter();
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		return;
	}
	if (bFiring)
	{
		Movement->AirControl = JetAirControl;
		SetJetSound(1);
		return;
	}
	// Steering in the air needs the jet switched on. It costs no stamina.
	const bool bCanSteer = bOn && HasJet() && bAirborne
		&& SteerAirControl > 0.0f && Character->CanUseJumpJet();
	Movement->AirControl = bCanSteer ? SteerAirControl : 0.0f;
	if (bCanSteer)
	{
		// Input may still be pending or already consumed, depending on tick order.
		const FVector Input = Character->GetPendingMovementInputVector() + Movement->GetCurrentAcceleration().GetSafeNormal2D();
		bSteering = Input.SizeSquared2D() > KINDA_SMALL_NUMBER;
	}
	SetJetSound(bSteering ? 2 : 0);
}

void UAstrosolJumpJetComponent::ApplyThrust(float DeltaTime)
{
	AAstrosolCharacter* Character = GetAstrosolCharacter();
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || DeltaTime <= 0.0f)
	{
		return;
	}

	// Gravity comes off after this tick, so allow for it to settle on the cap.
	const float CapCms = JetMaxClimbSpeed * 100.0f + FMath::Abs(Movement->GetGravityZ()) * DeltaTime;
	if (Movement->Velocity.Z > CapCms)
	{
		return;
	}

	Movement->Velocity.Z += JetThrust * 100.0f * DeltaTime;
	if (Movement->Velocity.Z > CapCms)
	{
		Movement->Velocity.Z = CapCms;
	}
}

void UAstrosolJumpJetComponent::DrainStamina(float DeltaTime)
{
	if (AstrosolDevFlags::UnlimitedJet())
	{
		Stamina = 1.0f;
		bLockedOut = false;
		return;
	}
	if (JetBurnSeconds <= 0.0f || DeltaTime <= 0.0f)
	{
		return;
	}

	Stamina -= DeltaTime / JetBurnSeconds;
	if (Stamina <= 0.0f)
	{
		Stamina = 0.0f;
		bLockedOut = true;
		bNeedNewPress = true;
		bWaitForApex = false;
		StopFiring();
	}
}

void UAstrosolJumpJetComponent::RechargeStamina(float DeltaTime)
{
	if (bFiring || Stamina >= 1.0f || JetBurnSeconds <= 0.0f || DeltaTime <= 0.0f)
	{
		RefreshLockout();
		return;
	}

	AAstrosolCharacter* Character = GetAstrosolCharacter();
	UAstrosolSurvivalComponent* Survival = Character ? Character->GetSurvival() : nullptr;
	if (!Survival)
	{
		return;
	}

	const float WantStamina = FMath::Min((RechargeRate / JetBurnSeconds) * DeltaTime, 1.0f - Stamina);
	const float WantBurnSeconds = WantStamina * JetBurnSeconds;
	const float GotBurnSeconds = Survival->DrawHydrogenSeconds(WantBurnSeconds);
	if (GotBurnSeconds > 0.0f)
	{
		Stamina = FMath::Min(1.0f, Stamina + GotBurnSeconds / JetBurnSeconds);
		if (Stamina > 1.0f - KINDA_SMALL_NUMBER)
		{
			Stamina = 1.0f;
		}
	}
	RefreshLockout();
}

void UAstrosolJumpJetComponent::RefreshLockout()
{
	if (AstrosolDevFlags::UnlimitedJet())
	{
		bLockedOut = false;
		Stamina = 1.0f;
		return;
	}
	if (bLockedOut && Stamina + KINDA_SMALL_NUMBER >= UnlockShare)
	{
		bLockedOut = false;
	}
}

bool UAstrosolJumpJetComponent::GaugeVisible() const
{
	return bOn && HasJet();
}

bool UAstrosolJumpJetComponent::StaminaChanging() const
{
	if (bFiring)
	{
		return true;
	}
	if (Stamina >= 1.0f - KINDA_SMALL_NUMBER)
	{
		return false;
	}
	AAstrosolCharacter* Character = GetAstrosolCharacter();
	const UAstrosolSurvivalComponent* Survival = Character ? Character->GetSurvival() : nullptr;
	return Survival && Survival->GetHydrogen() > 0.0f;
}

void UAstrosolJumpJetComponent::UpdateActivity()
{
	UpdateSteering();
	const bool bNeedFrameTick = (bAirborne && bOn && HasJet()) || (GaugeVisible() && StaminaChanging());
	SetComponentTickEnabled(bNeedFrameTick);
}

void UAstrosolJumpJetComponent::PushGauge()
{
	AAstrosolCharacter* Character = GetAstrosolCharacter();
	UAstrosolHudWidget* Hud = Character ? Character->GetHudWidget() : nullptr;
	if (!Hud)
	{
		return;
	}

	const UAstrosolSurvivalComponent* Survival = Character->GetSurvival();
	const float Hydrogen = Survival ? Survival->GetHydrogen() : 0.0f;
	const bool bShow = GaugeVisible();
	if (bShow == bShownGauge
		&& FMath::IsNearlyEqual(Stamina, ShownStamina, 0.001f)
		&& FMath::IsNearlyEqual(Hydrogen, ShownHydrogen, 0.05f)
		&& bLockedOut == bShownLocked)
	{
		return;
	}

	bShownGauge = bShow;
	ShownStamina = Stamina;
	ShownHydrogen = Hydrogen;
	bShownLocked = bLockedOut;
	Hud->SetJumpJetGauge(bShow, Stamina, bLockedOut, Hydrogen);
}

void UAstrosolJumpJetComponent::StepIdle()
{
	if (!IsComponentTickEnabled())
	{
		RechargeStamina(AstrosolJumpJet::IdleStepSeconds);
	}
	UpdateActivity();
	PushGauge();
}

void UAstrosolJumpJetComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AAstrosolCharacter* Character = GetAstrosolCharacter();
	if (!Character)
	{
		return;
	}

	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		bAirborne = Movement->IsFalling();
	}

	if (!Character->CanUseJumpJet())
	{
		StopFiring();
		bWaitForApex = false;
	}

	if (bWaitForApex && bJumpHeld && bAirborne && Character->GetVelocity().Z <= 0.0f)
	{
		bWaitForApex = false;
		TryStartFiring();
	}

	if (bFiring)
	{
		if (!bJumpHeld || !bAirborne || !CanFireNow())
		{
			StopFiring();
		}
		else
		{
			ApplyThrust(DeltaTime);
			DrainStamina(DeltaTime);
		}
	}

	UpdateSteering();
	if (!bFiring)
	{
		RechargeStamina(DeltaTime);
	}

	UpdateActivity();
	PushGauge();
}
