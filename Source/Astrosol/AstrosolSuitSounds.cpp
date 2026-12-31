#include "AstrosolSoundBoard.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolPcmWave.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolWristDisplay.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

static_assert(static_cast<int32>(EAstrosolAlarmStat::Count) == 9, "Alarm stat tracking must match Count");

namespace AstrosolSuitSounds
{
	constexpr float DefaultBreathVolume = 0.20f;
	constexpr float DefaultHumVolume = 0.25f;
	constexpr float DefaultSunshadeVolume = 0.45f;
	constexpr float DefaultFabricVolume = 0.35f;
	constexpr float DefaultClickVolume = 0.40f;
	constexpr float DefaultRadiationLowVolume = 0.30f;
	constexpr float DefaultRadiationHighVolume = 0.40f;
	constexpr float DefaultJumpJetVolume = 0.45f;
	constexpr float DefaultGruntVolume = 0.40f;
	constexpr float DefaultHungerVolume = 0.40f;
	constexpr float DefaultDryMouthVolume = 0.35f;
	constexpr float DefaultFootstepVolume = 0.40f;
	constexpr float DefaultAlarmMinorVolume = 0.40f;
	constexpr float DefaultAlarmMajorVolume = 0.45f;
	constexpr float DefaultAlarmCriticalVolume = 0.50f;
	constexpr float DefaultBreathCrossfade = 1.0f;
	constexpr float DefaultRadiationCrossfade = 0.5f;
	constexpr float DefaultJumpJetFadeIn = 0.08f;
	constexpr float DefaultJumpJetFadeOut = 0.15f;
	constexpr float DefaultSunshadeDownDelay = 0.30f;
	constexpr float DefaultSunshadeUpDelay = 0.35f;
	constexpr float DefaultFabricSpeed = 600.0f;
	constexpr float DefaultFabricSmooth = 0.1f;
	constexpr float DefaultFabricCooldown = 0.8f;
	constexpr float DefaultLaboredLinger = 3.0f;
	constexpr float DefaultRadiationNoneBelow = 0.5f;
	constexpr float DefaultRadiationHighAt = 5.0f;
	constexpr float DefaultGruntHealthBelow = 50.0f;
	constexpr float DefaultGruntMin = 8.0f;
	constexpr float DefaultGruntMax = 15.0f;
	constexpr float DefaultBodyMin = 15.0f;
	constexpr float DefaultBodyMax = 30.0f;
	constexpr float DefaultFootstepPan = 0.2f;
	constexpr float DefaultAlarmMajorRepeat = 30.0f;
	constexpr float DefaultAlarmCriticalRepeat = 10.0f;
	constexpr float DefaultAlarmFlicker = 3.0f;

	float Cfg(const TCHAR* Key, float Fallback)
	{
		return AstrosolGameConfig::GetFloat(Key, Fallback);
	}

	float ClampVolume(float Value)
	{
		return FMath::Clamp(Value, 0.0f, 4.0f);
	}

	void CollectOggNames(const TCHAR* Folder, TArray<FString>& OutNames)
	{
		TArray<FString> Found;
		const FString ContentDir = FPaths::ProjectContentDir() / TEXT("Astrosol/Audio") / Folder;
		IFileManager::Get().FindFiles(Found, *(ContentDir / TEXT("*.ogg")), true, false);
		if (Found.Num() == 0)
		{
			const FString AssetsDir = FPaths::ProjectDir() / TEXT("assets/audio") / Folder;
			IFileManager::Get().FindFiles(Found, *(AssetsDir / TEXT("*.ogg")), true, false);
		}
		Found.Sort();
		OutNames = MoveTemp(Found);
	}

	int32 PickNoRepeat(int32 Count, int32 Last)
	{
		if (Count <= 1)
		{
			return 0;
		}
		int32 Index = FMath::RandRange(0, Count - 1);
		if (Index == Last)
		{
			Index = (Index + 1 + FMath::RandRange(0, Count - 2)) % Count;
		}
		return Index;
	}

	bool Worse(EAstrosolAlarm A, EAstrosolAlarm B)
	{
		return static_cast<uint8>(A) > static_cast<uint8>(B);
	}
}

float UAstrosolSoundBoard::SuitVolume(const TCHAR* Key, float Fallback) const
{
	return AstrosolSuitSounds::ClampVolume(AstrosolSuitSounds::Cfg(Key, Fallback));
}

void UAstrosolSoundBoard::LoadOggFolder(const TCHAR* Folder, bool bLoop, TArray<TObjectPtr<UAstrosolPcmWave>>& OutWaves)
{
	TArray<FString> Names;
	AstrosolSuitSounds::CollectOggNames(Folder, Names);
	if (Names.Num() == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard missing folder"),
			TEXT("UAstrosolSoundBoard::LoadOggFolder"),
			FString::Printf(TEXT("No ogg files in assets/audio/%s"), Folder));
		return;
	}

	OutWaves.Reset();
	for (const FString& Name : Names)
	{
		const FString Relative = FString(Folder) / Name;
		if (UAstrosolPcmWave* Wave = LoadOgg(*Relative, bLoop))
		{
			OutWaves.Add(Wave);
		}
	}
}

void UAstrosolSoundBoard::PlaySuitWave(
	UAstrosolPcmWave* Wave,
	float Volume,
	TArray<TObjectPtr<UAudioComponent>>& Voices,
	int32& NextVoice,
	const TCHAR* CueName)
{
	if (!Wave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard suit cue"),
			TEXT("UAstrosolSoundBoard::PlaySuitWave"),
			FString::Printf(TEXT("Cue %s has no loaded wave"), CueName));
		return;
	}
	if (Volume <= 0.0f)
	{
		return;
	}
	if (Voices.Num() == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard suit cue"),
			TEXT("UAstrosolSoundBoard::PlaySuitWave"),
			FString::Printf(TEXT("No voices are available for %s"), CueName));
		return;
	}

	UAudioComponent* Voice = Voices[NextVoice];
	NextVoice = (NextVoice + 1) % Voices.Num();
	if (!Voice)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard suit cue"),
			TEXT("UAstrosolSoundBoard::PlaySuitWave"),
			FString::Printf(TEXT("Voice was missing for %s"), CueName));
		return;
	}

	Voice->Stop();
	Wave->RestartPlayback();
	Voice->SetSound(Wave);
	Voice->SetVolumeMultiplier(Volume);
	Voice->Play();
	// Procedural waves keep streaming silence after the clip, which would use up audio channels.
	if (UWorld* World = GetWorld())
	{
		TWeakObjectPtr<UAudioComponent> Weak(Voice);
		World->GetTimerManager().SetTimer(VoiceStops.FindOrAdd(Weak), FTimerDelegate::CreateWeakLambda(Voice, [Voice]() { Voice->Stop(); }),
			FMath::Max(Wave->Duration, 0.0f) + 0.3f, false);
	}
}

void UAstrosolSoundBoard::StartFadedLoop(
	UAudioComponent* Player,
	UAstrosolPcmWave* Wave,
	float Volume,
	float FadeSeconds,
	uint8& PlayingBit,
	uint8 Bit)
{
	if (!Player || !Wave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard suit loop"),
			TEXT("UAstrosolSoundBoard::StartFadedLoop"),
			TEXT("Loop player or wave is missing"));
		return;
	}
	if (Volume <= 0.0f)
	{
		return;
	}

	const bool bRestart = (PlayingBit & Bit) == 0 || !Player->IsPlaying() || Player->bIsFadingOut;
	Player->SetVolumeMultiplier(Volume);
	if (bRestart)
	{
		Wave->RestartPlayback();
		Player->FadeIn(FMath::Max(FadeSeconds, 0.0f));
	}
	PlayingBit |= Bit;
}

void UAstrosolSoundBoard::StopFadedLoop(UAudioComponent* Player, float FadeSeconds, uint8& PlayingBit, uint8 Bit)
{
	if ((PlayingBit & Bit) == 0)
	{
		return;
	}
	PlayingBit &= static_cast<uint8>(~Bit);
	if (Player && (Player->IsPlaying() || Player->bIsFadingOut))
	{
		Player->FadeOut(FMath::Max(FadeSeconds, 0.0f), 0.0f);
	}
}

void UAstrosolSoundBoard::LoadSuitSounds()
{
	if (bSuitSoundsLoaded)
	{
		return;
	}
	bSuitSoundsLoaded = true;

	BreathWaves.Reset();
	BreathWaves.Add(LoadOgg(TEXT("breathing/breath-calm.ogg"), true));
	BreathWaves.Add(LoadOgg(TEXT("breathing/breath-labored.ogg"), true));
	BreathWaves.Add(LoadOgg(TEXT("breathing/breath-strained.ogg"), true));

	SuitHumWave = LoadOgg(TEXT("suit-hum.ogg"), true);
	SunshadeDownWave = LoadOgg(TEXT("sunshade-down.ogg"), false);
	SunshadeUpWave = LoadOgg(TEXT("sunshade-up.ogg"), false);
	LoadOggFolder(TEXT("suit-fabric"), false, FabricWaves);
	InventoryOpenWave = LoadOgg(TEXT("inventory-open.ogg"), false);
	InventoryCloseWave = LoadOgg(TEXT("inventory-close.ogg"), false);
	ClickWave = LoadOgg(TEXT("suit-click.ogg"), false);
	RadiationWaves.Reset();
	RadiationWaves.Add(LoadOgg(TEXT("radiation-low.ogg"), true));
	RadiationWaves.Add(LoadOgg(TEXT("radiation-high.ogg"), true));
	JumpJetWave = LoadOgg(TEXT("jump-jet.ogg"), true);
	HungerWave = LoadOgg(TEXT("hunger-growl.ogg"), false);
	DryMouthWave = LoadOgg(TEXT("dry-mouth.ogg"), false);
	LoadOggFolder(TEXT("low-health-grunts"), false, GruntWaves);
	AlarmWaves.Reset();
	AlarmWaves.Add(LoadOgg(TEXT("alarms/alarm-minor.ogg"), false));
	AlarmWaves.Add(LoadOgg(TEXT("alarms/alarm-major.ogg"), false));
	AlarmWaves.Add(LoadOgg(TEXT("alarms/alarm-critical.ogg"), false));

	TArray<TObjectPtr<UAstrosolPcmWave>> FootstepSources;
	LoadOggFolder(TEXT("footsteps"), false, FootstepSources);
	FootstepLeftWaves.Reset();
	FootstepRightWaves.Reset();
	const float Pan = FMath::Clamp(AstrosolSuitSounds::Cfg(TEXT("footstep_pan"), AstrosolSuitSounds::DefaultFootstepPan), 0.0f, 1.0f);
	const float Opposite = 1.0f - Pan;
	for (UAstrosolPcmWave* Source : FootstepSources)
	{
		if (!Source)
		{
			continue;
		}
		UAstrosolPcmWave* Left = Source->MakeStereoPanned(this, 1.0f, Opposite);
		UAstrosolPcmWave* Right = Source->MakeStereoPanned(this, Opposite, 1.0f);
		if (!Left || !Right)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSoundBoard footstep pan"),
				TEXT("UAstrosolSoundBoard::LoadSuitSounds"),
				TEXT("Failed to build a panned footstep wave"));
			continue;
		}
		FootstepLeftWaves.Add(Left);
		FootstepRightWaves.Add(Right);
	}

	auto MakeVoices = [this](UAstrosolPcmWave* Seed, int32 Count, TArray<TObjectPtr<UAudioComponent>>& Voices, const TCHAR* Name)
	{
		Voices.Reset();
		if (!Seed)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSoundBoard suit voice"),
				TEXT("UAstrosolSoundBoard::LoadSuitSounds"),
				FString::Printf(TEXT("No seed wave for %s voices"), Name));
			return;
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (UAudioComponent* Voice = MakePlayer(Seed, 0.001f, false))
			{
				Voices.Add(Voice);
			}
		}
	};

	BreathPlayers.Reset();
	for (int32 Index = 0; Index < BreathLoopCount; ++Index)
	{
		UAstrosolPcmWave* Wave = BreathWaves.IsValidIndex(Index) ? BreathWaves[Index].Get() : nullptr;
		BreathPlayers.Add(Wave ? MakePlayer(Wave, FMath::Max(SuitVolume(TEXT("breath_volume"), BreathVolume), 0.001f), false) : nullptr);
	}

	SuitHumPlayer = SuitHumWave ? MakePlayer(SuitHumWave, FMath::Max(SuitVolume(TEXT("suit_hum_volume"), SuitHumVolume), 0.001f), false) : nullptr;
	MakeVoices(SunshadeDownWave ? SunshadeDownWave.Get() : SunshadeUpWave.Get(), SuitCueVoiceCount, SunshadeVoices, TEXT("sunshade"));
	MakeVoices(FabricWaves.Num() > 0 ? FabricWaves[0].Get() : nullptr, SuitCueVoiceCount, FabricVoices, TEXT("fabric"));
	MakeVoices(InventoryOpenWave ? InventoryOpenWave.Get() : InventoryCloseWave.Get(), 2, InventoryVoices, TEXT("inventory"));
	MakeVoices(ClickWave, SuitCueVoiceCount, ClickVoices, TEXT("click"));
	MakeVoices(HungerWave, SuitCueVoiceCount, HungerVoices, TEXT("hunger"));
	MakeVoices(DryMouthWave, SuitCueVoiceCount, DryMouthVoices, TEXT("dry mouth"));
	MakeVoices(GruntWaves.Num() > 0 ? GruntWaves[0].Get() : nullptr, SuitCueVoiceCount, GruntVoices, TEXT("grunt"));
	MakeVoices(FootstepLeftWaves.Num() > 0 ? FootstepLeftWaves[0].Get() : nullptr, FootstepVoiceCount, FootstepVoices, TEXT("footstep"));
	UAstrosolPcmWave* AlarmSeed = nullptr;
	for (UAstrosolPcmWave* Wave : AlarmWaves)
	{
		if (Wave)
		{
			AlarmSeed = Wave;
			break;
		}
	}
	MakeVoices(AlarmSeed, AlarmLevelCount, AlarmVoices, TEXT("alarm"));

	RadiationPlayers.Reset();
	for (int32 Index = 0; Index < RadiationLoopCount; ++Index)
	{
		UAstrosolPcmWave* Wave = RadiationWaves.IsValidIndex(Index) ? RadiationWaves[Index].Get() : nullptr;
		RadiationPlayers.Add(Wave ? MakePlayer(Wave, 0.001f, false) : nullptr);
	}
	JumpJetPlayer = JumpJetWave ? MakePlayer(JumpJetWave, FMath::Max(SuitVolume(TEXT("jump_jet_volume"), AstrosolSuitSounds::DefaultJumpJetVolume), 0.001f), false) : nullptr;
}

void UAstrosolSoundBoard::StopSuitSounds()
{
	auto StopPlayer = [](UAudioComponent* Player)
	{
		if (Player)
		{
			Player->Stop();
		}
	};
	auto StopVoices = [&StopPlayer](const TArray<TObjectPtr<UAudioComponent>>& Voices)
	{
		for (UAudioComponent* Voice : Voices)
		{
			StopPlayer(Voice);
		}
	};

	StopVoices(BreathPlayers);
	StopPlayer(SuitHumPlayer);
	StopVoices(SunshadeVoices);
	StopVoices(FabricVoices);
	StopVoices(InventoryVoices);
	StopVoices(ClickVoices);
	StopVoices(RadiationPlayers);
	StopPlayer(JumpJetPlayer);
	StopVoices(GruntVoices);
	StopVoices(HungerVoices);
	StopVoices(DryMouthVoices);
	StopVoices(FootstepVoices);
	StopVoices(AlarmVoices);

	BreathPlaying = 0;
	RadiationPlaying = 0;
	CurrentBreath = INDEX_NONE;
	CurrentRadiation = INDEX_NONE;
	bJumpJetPlaying = false;
	bHumCut = false;
	JumpJetShare = 0.0f;
	bHeadTracking = false;
}

void UAstrosolSoundBoard::StartSuitHum()
{
	EnsureLoaded();
	if (!SuitHumPlayer || !SuitHumWave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard suit hum"),
			TEXT("UAstrosolSoundBoard::StartSuitHum"),
			TEXT("Suit hum player or suit-hum.ogg wave is missing"));
		return;
	}
	const float Volume = SuitVolume(TEXT("suit_hum_volume"), SuitHumVolume);
	if (Volume <= 0.0f)
	{
		return;
	}
	SuitHumPlayer->SetVolumeMultiplier(Volume);
	if (!SuitHumPlayer->IsPlaying())
	{
		SuitHumWave->RestartPlayback();
		SuitHumPlayer->Play();
	}
}

void UAstrosolSoundBoard::UpdateSuitSounds(const AAstrosolCharacter& Character)
{
	EnsureLoaded();
	// The hum runs on suit power.
	const UAstrosolSurvivalComponent* Power = Character.GetSurvival();
	const bool bPowered = !Power || Power->GetSuitEnergy() > 0.0f;
	if (SuitHumPlayer && !bPowered && !bHumCut)
	{
		bHumCut = true;
		SuitHumPlayer->FadeOut(0.6f, 0.0f);
	}
	else if (SuitHumPlayer && bPowered && bHumCut)
	{
		bHumCut = false;
		const float HumVolume = SuitVolume(TEXT("suit_hum_volume"), SuitHumVolume);
		if (SuitHumWave && HumVolume > 0.0f)
		{
			SuitHumPlayer->Stop();
			SuitHumPlayer->SetVolumeMultiplier(HumVolume);
			SuitHumWave->RestartPlayback();
			SuitHumPlayer->FadeIn(0.6f);
		}
	}
	else if (SuitHumPlayer && bPowered && !SuitHumPlayer->IsPlaying())
	{
		StartSuitHum();
	}

	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (LastSuitSoundTime >= 0.0 && Now + 0.0001 < LastSuitSoundTime)
	{
		LastSuitSoundTime = Now;
	}
	LastSuitSoundTime = Now;

	const UAstrosolSurvivalComponent* Survival = Character.GetSurvival();
	if (!Survival)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard suit sounds"),
			TEXT("UAstrosolSoundBoard::UpdateSuitSounds"),
			TEXT("Character has no survival component"));
		return;
	}

	const FAstrosolVitals Vitals = FAstrosolVitals::Read(*Survival);
	const FAstrosolVitalLimits Limits = FAstrosolVitalLimits::Load();
	const bool bHeld = Character.IsSpawnHeld();
	const float BreathVol = SuitVolume(TEXT("breath_volume"), AstrosolSuitSounds::DefaultBreathVolume);
	const float BreathFade = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("breath_crossfade"), AstrosolSuitSounds::DefaultBreathCrossfade), 0.0f);
	const float Linger = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("breath_labored_linger"), AstrosolSuitSounds::DefaultLaboredLinger), 0.0f);

	if (Character.IsSprinting())
	{
		LaboredUntil = Now + Linger;
	}

	int32 WantedBreath = 0;
	if (Vitals.Oxygen <= 0.0f)
	{
		WantedBreath = 2;
	}
	else if (Vitals.Oxygen < Limits.LowOxygen || Character.IsSprinting() || Now < LaboredUntil)
	{
		WantedBreath = 1;
	}

	if (WantedBreath != CurrentBreath)
	{
		for (int32 Index = 0; Index < BreathPlayers.Num(); ++Index)
		{
			UAudioComponent* Player = BreathPlayers[Index];
			UAstrosolPcmWave* Wave = BreathWaves.IsValidIndex(Index) ? BreathWaves[Index].Get() : nullptr;
			const uint8 Bit = static_cast<uint8>(1u << Index);
			if (Index == WantedBreath)
			{
				StartFadedLoop(Player, Wave, BreathVol, BreathFade, BreathPlaying, Bit);
			}
			else
			{
				StopFadedLoop(Player, BreathFade, BreathPlaying, Bit);
			}
		}
		CurrentBreath = WantedBreath;
	}

	const float RadNone = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("dose_gain_from_rads"), AstrosolSuitSounds::DefaultRadiationNoneBelow), 0.0f);
	const float RadHigh = AstrosolSuitSounds::Cfg(TEXT("radiation_high_at"), AstrosolSuitSounds::DefaultRadiationHighAt);
	const float RadFade = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("radiation_crossfade"), AstrosolSuitSounds::DefaultRadiationCrossfade), 0.0f);
	int32 WantedRad = INDEX_NONE;
	if (!bHeld && Vitals.Rads > 0.0f && Vitals.Rads >= RadNone)
	{
		WantedRad = Vitals.Rads >= RadHigh ? 1 : 0;
	}

	if (WantedRad != CurrentRadiation)
	{
		for (int32 Index = 0; Index < RadiationPlayers.Num(); ++Index)
		{
			UAudioComponent* Player = RadiationPlayers[Index];
			UAstrosolPcmWave* Wave = RadiationWaves.IsValidIndex(Index) ? RadiationWaves[Index].Get() : nullptr;
			const uint8 Bit = static_cast<uint8>(1u << Index);
			if (Index == WantedRad)
			{
				const float Volume = Index == 0
					? SuitVolume(TEXT("radiation_low_volume"), AstrosolSuitSounds::DefaultRadiationLowVolume)
					: SuitVolume(TEXT("radiation_high_volume"), AstrosolSuitSounds::DefaultRadiationHighVolume);
				StartFadedLoop(Player, Wave, Volume, RadFade, RadiationPlaying, Bit);
			}
			else
			{
				StopFadedLoop(Player, RadFade, RadiationPlaying, Bit);
			}
		}
		CurrentRadiation = WantedRad;
	}

	if (bHeld)
	{
		return;
	}

	const float GruntBelow = AstrosolSuitSounds::Cfg(TEXT("grunt_health_below"), AstrosolSuitSounds::DefaultGruntHealthBelow);
	const bool bLowHealth = Vitals.Health < GruntBelow;
	if (bLowHealth)
	{
		if (!bWasLowHealth || Now >= NextGruntTime)
		{
			if (GruntWaves.Num() > 0)
			{
				const int32 Pick = AstrosolSuitSounds::PickNoRepeat(GruntWaves.Num(), LastGruntIndex);
				LastGruntIndex = Pick;
				PlaySuitWave(
					GruntWaves[Pick],
					SuitVolume(TEXT("grunt_volume"), AstrosolSuitSounds::DefaultGruntVolume),
					GruntVoices,
					NextGruntVoice,
					TEXT("grunt"));
			}
			const float MinGap = AstrosolSuitSounds::Cfg(TEXT("grunt_interval_min"), AstrosolSuitSounds::DefaultGruntMin);
			const float MaxGap = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("grunt_interval_max"), AstrosolSuitSounds::DefaultGruntMax), MinGap);
			NextGruntTime = Now + FMath::FRandRange(MinGap, MaxGap);
		}
	}
	bWasLowHealth = bLowHealth;

	const bool bHungry = Vitals.Hunger < Limits.LowHunger;
	if (bHungry)
	{
		if (!bWasHungry || Now >= NextHungerTime)
		{
			PlaySuitWave(
				HungerWave,
				SuitVolume(TEXT("hunger_growl_volume"), AstrosolSuitSounds::DefaultHungerVolume),
				HungerVoices,
				NextHungerVoice,
				TEXT("hunger"));
			const float MinGap = AstrosolSuitSounds::Cfg(TEXT("body_cue_interval_min"), AstrosolSuitSounds::DefaultBodyMin);
			const float MaxGap = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("body_cue_interval_max"), AstrosolSuitSounds::DefaultBodyMax), MinGap);
			NextHungerTime = Now + FMath::FRandRange(MinGap, MaxGap);
		}
	}
	bWasHungry = bHungry;

	const bool bThirsty = Vitals.Thirst < Limits.LowThirst;
	if (bThirsty)
	{
		if (!bWasThirsty || Now >= NextThirstTime)
		{
			PlaySuitWave(
				DryMouthWave,
				SuitVolume(TEXT("dry_mouth_volume"), AstrosolSuitSounds::DefaultDryMouthVolume),
				DryMouthVoices,
				NextDryMouthVoice,
				TEXT("dry mouth"));
			const float MinGap = AstrosolSuitSounds::Cfg(TEXT("body_cue_interval_min"), AstrosolSuitSounds::DefaultBodyMin);
			const float MaxGap = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("body_cue_interval_max"), AstrosolSuitSounds::DefaultBodyMax), MinGap);
			NextThirstTime = Now + FMath::FRandRange(MinGap, MaxGap);
		}
	}
	bWasThirsty = bThirsty;

	const float Flicker = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("alarm_flicker_cooldown"), AstrosolSuitSounds::DefaultAlarmFlicker), 0.0f);
	EAstrosolAlarm Worst = EAstrosolAlarm::None;
	EAstrosolAlarm Risen = EAstrosolAlarm::None;
	for (int32 Index = 0; Index < static_cast<int32>(EAstrosolAlarmStat::Count); ++Index)
	{
		const EAstrosolAlarm Alarm = Limits.StatAlarm(static_cast<EAstrosolAlarmStat>(Index), Vitals);
		const EAstrosolAlarm Previous = static_cast<EAstrosolAlarm>(LastStatAlarm[Index]);
		// A rise inside the cooldown waits, so a quick jump to a worse level still sounds.
		if (AstrosolSuitSounds::Worse(Alarm, Previous) && Now - LastStatRiseTime[Index] < Flicker)
		{
			if (AstrosolSuitSounds::Worse(Alarm, Worst))
			{
				Worst = Alarm;
			}
			continue;
		}
		if (AstrosolSuitSounds::Worse(Alarm, Previous))
		{
			if (AstrosolSuitSounds::Worse(Alarm, Risen) || Risen == EAstrosolAlarm::None)
			{
				Risen = Alarm;
			}
			LastStatRiseTime[Index] = Now;
		}
		LastStatAlarm[Index] = static_cast<uint8>(Alarm);
		if (AstrosolSuitSounds::Worse(Alarm, Worst))
		{
			Worst = Alarm;
		}
	}

	auto PlayAlarm = [this](EAstrosolAlarm Alarm)
	{
		const int32 WaveIndex = static_cast<int32>(Alarm) - 1;
		if (!AlarmWaves.IsValidIndex(WaveIndex))
		{
			AstrosolLogFailure(
				TEXT("AstrosolSoundBoard alarm"),
				TEXT("UAstrosolSoundBoard::UpdateSuitSounds"),
				FString::Printf(TEXT("Alarm wave %d is missing"), WaveIndex));
			return;
		}
		float Volume = AstrosolSuitSounds::DefaultAlarmMinorVolume;
		const TCHAR* Key = TEXT("alarm_minor_volume");
		if (Alarm == EAstrosolAlarm::Major)
		{
			Volume = AstrosolSuitSounds::DefaultAlarmMajorVolume;
			Key = TEXT("alarm_major_volume");
		}
		else if (Alarm == EAstrosolAlarm::Critical)
		{
			Volume = AstrosolSuitSounds::DefaultAlarmCriticalVolume;
			Key = TEXT("alarm_critical_volume");
		}
		PlaySuitWave(AlarmWaves[WaveIndex], SuitVolume(Key, Volume), AlarmVoices, NextAlarmVoice, TEXT("alarm"));
	};

	if (Risen != EAstrosolAlarm::None)
	{
		PlayAlarm(Risen);
		if (!AstrosolSuitSounds::Worse(Worst, Risen))
		{
			LastAlarmPlayTime = Now;
		}
	}
	else if (Worst == EAstrosolAlarm::Major || Worst == EAstrosolAlarm::Critical)
	{
		const float Repeat = Worst == EAstrosolAlarm::Critical
			? AstrosolSuitSounds::Cfg(TEXT("alarm_critical_repeat"), AstrosolSuitSounds::DefaultAlarmCriticalRepeat)
			: AstrosolSuitSounds::Cfg(TEXT("alarm_major_repeat"), AstrosolSuitSounds::DefaultAlarmMajorRepeat);
		if (Now - LastAlarmPlayTime >= FMath::Max(Repeat, 0.1f))
		{
			PlayAlarm(Worst);
			LastAlarmPlayTime = Now;
		}
	}
}

void UAstrosolSoundBoard::TrackHeadTurn(const FRotator& Look, float DeltaSeconds, bool bActive)
{
	EnsureLoaded();
	if (!bActive)
	{
		bHeadTracking = false;
		HeadSpeed = 0.0f;
		return;
	}

	if (!bHeadTracking)
	{
		HeadYaw = Look.Yaw;
		HeadPitch = Look.Pitch;
		HeadSpeed = 0.0f;
		bHeadTracking = true;
		return;
	}

	const float Dt = FMath::Max(DeltaSeconds, 0.0f);
	if (Dt <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const float YawDelta = FMath::FindDeltaAngleDegrees(HeadYaw, Look.Yaw);
	const float PitchDelta = FMath::FindDeltaAngleDegrees(HeadPitch, Look.Pitch);
	HeadYaw = Look.Yaw;
	HeadPitch = Look.Pitch;
	const float Raw = FMath::Sqrt(YawDelta * YawDelta + PitchDelta * PitchDelta) / Dt;
	const float Smooth = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("fabric_smooth_seconds"), AstrosolSuitSounds::DefaultFabricSmooth), 0.001f);
	const float Alpha = 1.0f - FMath::Exp(-Dt / Smooth);
	HeadSpeed += (Raw - HeadSpeed) * Alpha;

	const float Threshold = AstrosolSuitSounds::Cfg(TEXT("fabric_speed_threshold"), AstrosolSuitSounds::DefaultFabricSpeed);
	const float Cooldown = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("fabric_cooldown"), AstrosolSuitSounds::DefaultFabricCooldown), 0.0f);
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (HeadSpeed >= Threshold && Now - LastFabricTime >= Cooldown && FabricWaves.Num() > 0)
	{
		LastFabricIndex = AstrosolSuitSounds::PickNoRepeat(FabricWaves.Num(), LastFabricIndex);
		PlaySuitWave(
			FabricWaves[LastFabricIndex],
			SuitVolume(TEXT("fabric_volume"), AstrosolSuitSounds::DefaultFabricVolume),
			FabricVoices,
			NextFabricVoice,
			TEXT("fabric"));
		LastFabricTime = Now;
	}
}

void UAstrosolSoundBoard::PlaySunshade(bool bDown)
{
	EnsureLoaded();
	bSunshadeDown = bDown;
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard sunshade"),
			TEXT("UAstrosolSoundBoard::PlaySunshade"),
			TEXT("Sound board has no world for the sunshade delay"));
		return;
	}

	World->GetTimerManager().ClearTimer(SunshadeTimer);
	const float Delay = bDown
		? FMath::Max(AstrosolSuitSounds::Cfg(TEXT("sunshade_down_delay"), AstrosolSuitSounds::DefaultSunshadeDownDelay), 0.0f)
		: FMath::Max(AstrosolSuitSounds::Cfg(TEXT("sunshade_up_delay"), AstrosolSuitSounds::DefaultSunshadeUpDelay), 0.0f);
	if (Delay <= 0.0f)
	{
		PlaySunshadeNow();
		return;
	}
	World->GetTimerManager().SetTimer(SunshadeTimer, this, &UAstrosolSoundBoard::PlaySunshadeNow, Delay, false);
}

void UAstrosolSoundBoard::PlaySunshadeNow()
{
	PlaySuitWave(
		bSunshadeDown ? SunshadeDownWave.Get() : SunshadeUpWave.Get(),
		SuitVolume(TEXT("sunshade_volume"), AstrosolSuitSounds::DefaultSunshadeVolume),
		SunshadeVoices,
		NextSunshadeVoice,
		bSunshadeDown ? TEXT("sunshade down") : TEXT("sunshade up"));
}

void UAstrosolSoundBoard::PlayUiClick()
{
	EnsureLoaded();
	PlaySuitWave(ClickWave, SuitVolume(TEXT("ui_click_volume"), 0.25f), ClickVoices, NextClickVoice, TEXT("ui click"));
}

void UAstrosolSoundBoard::PlayInventory(bool bOpen)
{
	EnsureLoaded();
	PlaySuitWave(bOpen ? InventoryOpenWave.Get() : InventoryCloseWave.Get(), SuitVolume(TEXT("inventory_volume"), 0.45f), InventoryVoices, NextInventoryVoice, bOpen ? TEXT("inventory open") : TEXT("inventory close"));
}

void UAstrosolSoundBoard::PlaySuitClick()
{
	EnsureLoaded();
	PlaySuitWave(
		ClickWave,
		SuitVolume(TEXT("suit_click_volume"), AstrosolSuitSounds::DefaultClickVolume),
		ClickVoices,
		NextClickVoice,
		TEXT("suit click"));
}

void UAstrosolSoundBoard::PlayFootstep(bool bLeft)
{
	EnsureLoaded();
	const TArray<TObjectPtr<UAstrosolPcmWave>>& Waves = bLeft ? FootstepLeftWaves : FootstepRightWaves;
	if (Waves.Num() == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard footstep"),
			TEXT("UAstrosolSoundBoard::PlayFootstep"),
			TEXT("No panned footstep waves are loaded"));
		return;
	}
	const int32 Pick = AstrosolSuitSounds::PickNoRepeat(Waves.Num(), LastFootstepIndex);
	LastFootstepIndex = Pick;
	PlaySuitWave(
		Waves[Pick],
		SuitVolume(TEXT("footstep_volume"), AstrosolSuitSounds::DefaultFootstepVolume),
		FootstepVoices,
		NextFootstepVoice,
		bLeft ? TEXT("footstep left") : TEXT("footstep right"));
}

void UAstrosolSoundBoard::SetJumpJetSound(float Share)
{
	EnsureLoaded();
	const float Clamped = FMath::Clamp(Share, 0.0f, 1.0f);
	const float Volume = SuitVolume(TEXT("jump_jet_volume"), AstrosolSuitSounds::DefaultJumpJetVolume);
	const float FadeIn = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("jump_jet_fade_in"), AstrosolSuitSounds::DefaultJumpJetFadeIn), 0.0f);
	const float FadeOut = FMath::Max(AstrosolSuitSounds::Cfg(TEXT("jump_jet_fade_out"), AstrosolSuitSounds::DefaultJumpJetFadeOut), 0.0f);

	if (!JumpJetPlayer || !JumpJetWave)
	{
		if (Clamped > 0.0f)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSoundBoard jump jet"),
				TEXT("UAstrosolSoundBoard::SetJumpJetSound"),
				TEXT("Jump jet player or jump-jet.ogg wave is missing"));
		}
		return;
	}

	if (Clamped <= 0.0f || Volume <= 0.0f)
	{
		if (bJumpJetPlaying)
		{
			JumpJetPlayer->FadeOut(FadeOut, 0.0f);
			bJumpJetPlaying = false;
		}
		JumpJetShare = 0.0f;
		return;
	}

	JumpJetPlayer->SetVolumeMultiplier(Volume);
	if (!bJumpJetPlaying || !JumpJetPlayer->IsPlaying() || JumpJetPlayer->bIsFadingOut)
	{
		JumpJetWave->RestartPlayback();
		JumpJetPlayer->FadeIn(FadeIn, Clamped);
		bJumpJetPlaying = true;
	}
	else if (!FMath::IsNearlyEqual(JumpJetShare, Clamped, 0.01f))
	{
		JumpJetPlayer->AdjustVolume(FadeIn, Clamped);
	}
	JumpJetShare = Clamped;
}
