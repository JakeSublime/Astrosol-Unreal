#include "AstrosolSoundBoard.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"
#include "AstrosolPcmWave.h"
#include "AudioDecompress.h"
#include "Components/AudioComponent.h"
#include "Decoders/VorbisAudioInfo.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

/**
 * FSoundQualityInfo is forward-declared in AudioDecompress.h. The layout matches
 * Interfaces/IAudioFormat.h so the Vorbis decoder can fill sample data size.
 */
struct FSoundQualityInfo
{
	int32 Quality = 0;
	uint32 NumChannels = 0;
	uint32 SampleRate = 0;
	uint32 SampleDataSize = 0;
	float Duration = 0.f;
	bool bStreaming = false;
	FString DebugName;
};

namespace AstrosolSound
{
	struct FPodSound
	{
		const TCHAR* File;
		const TCHAR* VolumeKey;
		bool bLoop;
	};

	// Same order as EAstrosolPodSound.
	const FPodSound PodSounds[] = {
		{ TEXT("pod-sounds/pod-alarm.ogg"), TEXT("pod_alarm_volume"), true },
		{ TEXT("pod-sounds/pod-rattle.ogg"), TEXT("pod_rattle_volume"), true },
		{ TEXT("pod-sounds/pod-thrusters.ogg"), TEXT("pod_thrusters_volume"), true },
		{ TEXT("pod-sounds/pod-touchdown.ogg"), TEXT("pod_touchdown_volume"), false },
		{ TEXT("pod-sounds/pod-hatch-blast.ogg"), TEXT("pod_hatch_blast_volume"), false },
		{ TEXT("pod-sounds/pod-fall.ogg"), TEXT("pod_fall_volume"), false },
	};
	static_assert(UE_ARRAY_COUNT(PodSounds) == static_cast<int32>(EAstrosolPodSound::Count), "Each pod sound needs a file");

	float PodSoundVolume(int32 Index)
	{
		const float Master = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("pod_volume"), UAstrosolSoundBoard::PodVolume), 0.0f, 4.0f);
		return Master * FMath::Clamp(AstrosolGameConfig::GetFloat(PodSounds[Index].VolumeKey, 1.0f), 0.0f, 4.0f);
	}

	float BedVolume()
	{
		return AstrosolGameConfig::GetFloat(TEXT("bed_volume"), UAstrosolSoundBoard::BedOpenVolume);
	}

	float BreathLoopVolume()
	{
		return FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("breath_volume"), UAstrosolSoundBoard::BreathVolume), 0.0f, 4.0f);
	}

	float CueVolume()
	{
		return AstrosolGameConfig::GetFloat(TEXT("one_shot_volume"), UAstrosolSoundBoard::OneShotVolume);
	}
}

bool UAstrosolSoundBoard::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAstrosolSoundBoard::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	EnsureLoaded();
	StartBed();
	StartBreath();
	StartSuitHum();
}

void UAstrosolSoundBoard::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ConverterBlipTimer);
		World->GetTimerManager().ClearTimer(SunshadeTimer);
	}

	auto StopPlayer = [](UAudioComponent* Player)
	{
		if (Player)
		{
			Player->Stop();
		}
	};
	StopPlayer(BedPlayer);
	StopPlayer(ConverterLoopPlayer);
	StopPlayer(ConverterBlipPlayer);
	StopPlayer(GasLeakPlayer);
	StopAllPodSounds();
	for (UAudioComponent* Voice : CueVoices)
	{
		StopPlayer(Voice);
	}
	StopSuitSounds();

	Super::Deinitialize();
}

UAstrosolSoundBoard* UAstrosolSoundBoard::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}
	const UWorld* World = WorldContextObject->GetWorld();
	return World ? World->GetSubsystem<UAstrosolSoundBoard>() : nullptr;
}

void UAstrosolSoundBoard::PlayJump()
{
	EnsureLoaded();
	PlayCue(JumpWave, TEXT("jump"));
}

void UAstrosolSoundBoard::PlayLand()
{
	EnsureLoaded();
	PlayCue(LandWave, TEXT("land"));
}

void UAstrosolSoundBoard::PlayFlashlight()
{
	EnsureLoaded();
	const float Volume = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("flashlight_volume"), 1.0f), 0.0f, 4.0f);
	if (Volume > 0.0f)
	{
		PlayCue(FlashlightWave, TEXT("flashlight"), Volume);
	}
}

void UAstrosolSoundBoard::PlayMine()
{
	EnsureLoaded();
	PlayCue(MineWave, TEXT("mine"));
}

void UAstrosolSoundBoard::PlayPlace()
{
	EnsureLoaded();
	PlayCue(PlaceWave, TEXT("place"));
}

void UAstrosolSoundBoard::PlayDamage()
{
	EnsureLoaded();
	PlayCue(DamageWave, TEXT("damage"));
}

void UAstrosolSoundBoard::PlayFlashlight(const UObject* WorldContextObject)
{
	if (UAstrosolSoundBoard* Board = Get(WorldContextObject))
	{
		Board->PlayFlashlight();
	}
}

void UAstrosolSoundBoard::PlayJump(const UObject* WorldContextObject)
{
	if (UAstrosolSoundBoard* Board = Get(WorldContextObject))
	{
		Board->PlayJump();
	}
}

void UAstrosolSoundBoard::PlayLand(const UObject* WorldContextObject)
{
	if (UAstrosolSoundBoard* Board = Get(WorldContextObject))
	{
		Board->PlayLand();
	}
}

void UAstrosolSoundBoard::PlayMine(const UObject* WorldContextObject)
{
	if (UAstrosolSoundBoard* Board = Get(WorldContextObject))
	{
		Board->PlayMine();
	}
}

void UAstrosolSoundBoard::PlayPlace(const UObject* WorldContextObject)
{
	if (UAstrosolSoundBoard* Board = Get(WorldContextObject))
	{
		Board->PlayPlace();
	}
}

void UAstrosolSoundBoard::PlayDamage(const UObject* WorldContextObject)
{
	if (UAstrosolSoundBoard* Board = Get(WorldContextObject))
	{
		Board->PlayDamage();
	}
}

void UAstrosolSoundBoard::SetConverterLoop(bool bActive)
{
	EnsureLoaded();
	SetLoopPlaying(ConverterLoopPlayer, ConverterLoopWave, bActive, TEXT("converter"));
}

void UAstrosolSoundBoard::PlayConverterBlip()
{
	EnsureLoaded();
	if (!ConverterBlipPlayer || !ConverterBlipWave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard converter blip"),
			TEXT("UAstrosolSoundBoard::PlayConverterBlip"),
			TEXT("Converter blip player or matter-converter.ogg wave is missing"));
		return;
	}

	ConverterBlipWave->RestartPlayback();
	ConverterBlipPlayer->SetVolumeMultiplier(AstrosolSound::CueVolume());
	ConverterBlipPlayer->Play();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ConverterBlipTimer,
			this,
			&UAstrosolSoundBoard::StopConverterBlip,
			ConverterBlipSeconds,
			false);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard converter blip"),
			TEXT("UAstrosolSoundBoard::PlayConverterBlip"),
			TEXT("Sound board has no world for the 0.1 s blip timer"));
	}
}

void UAstrosolSoundBoard::SetGasLeakLoop(bool bActive)
{
	EnsureLoaded();
	if (!GasLeakPlayer || !GasLeakWave)
	{
		if (bActive)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSoundBoard loop"),
				TEXT("UAstrosolSoundBoard::SetGasLeakLoop"),
				TEXT("gas leak loop player or wave is missing"));
		}
		return;
	}

	if (bActive)
	{
		GasLeakPlayer->SetVolumeMultiplier(FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("gas_leak_volume"), GasLeakVolume), 0.0f, 4.0f));
		if (!GasLeakPlayer->IsPlaying())
		{
			GasLeakWave->RestartPlayback();
			GasLeakPlayer->Play();
		}
	}
	else if (GasLeakPlayer->IsPlaying())
	{
		GasLeakPlayer->Stop();
	}
}

void UAstrosolSoundBoard::StartBed()
{
	EnsureLoaded();
	if (!BedPlayer || !BedWave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard bed"),
			TEXT("UAstrosolSoundBoard::StartBed"),
			TEXT("Bed player or bed.ogg wave is missing"));
		return;
	}

	BedPlayer->SetVolumeMultiplier(AstrosolSound::BedVolume());
	if (!BedPlayer->IsPlaying())
	{
		BedWave->RestartPlayback();
		BedPlayer->Play();
	}
}

void UAstrosolSoundBoard::StartBreath()
{
	EnsureLoaded();
	UAstrosolPcmWave* Wave = BreathWaves.IsValidIndex(0) ? BreathWaves[0].Get() : nullptr;
	UAudioComponent* Player = BreathPlayers.IsValidIndex(0) ? BreathPlayers[0].Get() : nullptr;
	if (!Player || !Wave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard breath"),
			TEXT("UAstrosolSoundBoard::StartBreath"),
			TEXT("Breath player or breathing/breath-calm.ogg wave is missing"));
		return;
	}
	const float Volume = AstrosolSound::BreathLoopVolume();
	if (Volume <= 0.0f)
	{
		return;
	}
	Player->SetVolumeMultiplier(Volume);
	if (!Player->IsPlaying())
	{
		Wave->RestartPlayback();
		Player->Play();
	}
	CurrentBreath = 0;
	BreathPlaying |= 1u;
}

void UAstrosolSoundBoard::LoadPodSounds()
{
	EnsureLoaded();
	if (PodWaves.Num() > 0)
	{
		return;
	}
	for (int32 Index = 0; Index < static_cast<int32>(EAstrosolPodSound::Count); ++Index)
	{
		const AstrosolSound::FPodSound& Info = AstrosolSound::PodSounds[Index];
		UAstrosolPcmWave* Wave = LoadOgg(Info.File, Info.bLoop);
		if (Wave && Index == static_cast<int32>(EAstrosolPodSound::Alarm))
		{
			Wave->AddLoopGap(FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("pod_alarm_gap"), 1.0f), 0.0f, 20.0f));
		}
		PodWaves.Add(Wave);
		PodPlayers.Add(Wave ? MakePlayer(Wave, FMath::Max(AstrosolSound::PodSoundVolume(Index), 0.001f), false) : nullptr);
	}
}

void UAstrosolSoundBoard::StartPodSound(EAstrosolPodSound Sound, float FadeInSeconds)
{
	LoadPodSounds();
	const int32 Index = static_cast<int32>(Sound);
	UAudioComponent* Player = PodPlayers.IsValidIndex(Index) ? PodPlayers[Index].Get() : nullptr;
	UAstrosolPcmWave* Wave = PodWaves.IsValidIndex(Index) ? PodWaves[Index].Get() : nullptr;
	if (!Player || !Wave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard pod sound"),
			TEXT("UAstrosolSoundBoard::StartPodSound"),
			FString::Printf(TEXT("Drop pod sound %d has no player or wave"), Index));
		return;
	}
	const float Volume = AstrosolSound::PodSoundVolume(Index);
	if (Volume <= 0.0f)
	{
		return;
	}
	Player->Stop();
	Wave->RestartPlayback();
	Player->SetVolumeMultiplier(Volume);
	Player->FadeIn(FMath::Max(FadeInSeconds, 0.0f));
	PodPlaying |= 1u << Index;
}

void UAstrosolSoundBoard::StopPodSound(EAstrosolPodSound Sound, float FadeOutSeconds)
{
	const int32 Index = static_cast<int32>(Sound);
	if ((PodPlaying & (1u << Index)) == 0 || !PodPlayers.IsValidIndex(Index))
	{
		return;
	}
	PodPlaying &= ~(1u << Index);
	if (UAudioComponent* Player = PodPlayers[Index])
	{
		Player->FadeOut(FMath::Max(FadeOutSeconds, 0.0f), 0.0f);
	}
}

void UAstrosolSoundBoard::EasePodSound(EAstrosolPodSound Sound, float Share, float Seconds)
{
	const int32 Index = static_cast<int32>(Sound);
	if ((PodPlaying & (1u << Index)) == 0 || !PodPlayers.IsValidIndex(Index))
	{
		return;
	}
	if (UAudioComponent* Player = PodPlayers[Index])
	{
		// Zero would end the sound, and the stop cue still needs it.
		Player->AdjustVolume(FMath::Max(Seconds, 0.0f), FMath::Clamp(Share, 0.01f, 1.0f));
	}
}

void UAstrosolSoundBoard::StopAllPodSounds()
{
	PodPlaying = 0;
	for (UAudioComponent* Player : PodPlayers)
	{
		if (Player)
		{
			Player->Stop();
		}
	}
}

void UAstrosolSoundBoard::EnsureLoaded()
{
	if (!bLoaded)
	{
		LoadAll();
	}
}

void UAstrosolSoundBoard::LoadAll()
{
	bLoaded = true;

#if PLATFORM_WINDOWS
	LoadVorbisLibraries();
#endif

	BedWave = LoadOgg(TEXT("bed.ogg"), true);
	ConverterLoopWave = LoadOgg(TEXT("matter-converter.ogg"), true);
	ConverterBlipWave = LoadOgg(TEXT("matter-converter.ogg"), false);
	GasLeakWave = LoadOgg(TEXT("gas-leak.ogg"), true);
	JumpWave = LoadOgg(TEXT("jump.ogg"), false);
	LandWave = LoadOgg(TEXT("land.ogg"), false);
	FlashlightWave = LoadOgg(TEXT("flashlight.ogg"), false);
	MineWave = LoadOgg(TEXT("mine.ogg"), false);
	PlaceWave = LoadOgg(TEXT("place.ogg"), false);
	DamageWave = LoadOgg(TEXT("damage.ogg"), false);

	BedPlayer = MakePlayer(BedWave, AstrosolSound::BedVolume(), false);
	ConverterLoopPlayer = MakePlayer(ConverterLoopWave, AstrosolSound::CueVolume(), false);
	ConverterBlipPlayer = MakePlayer(ConverterBlipWave, AstrosolSound::CueVolume(), false);
	GasLeakPlayer = MakePlayer(
		GasLeakWave,
		FMath::Max(FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("gas_leak_volume"), GasLeakVolume), 0.0f, 4.0f), 0.001f),
		false);

	UAstrosolPcmWave* CueSeed = JumpWave ? JumpWave.Get() : MineWave.Get();
	CueVoices.Reset();
	for (int32 Index = 0; Index < CueVoiceCount; ++Index)
	{
		UAudioComponent* Voice = MakePlayer(CueSeed, AstrosolSound::CueVolume(), false);
		if (!Voice)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSoundBoard cue voice"),
				TEXT("UAstrosolSoundBoard::LoadAll"),
				FString::Printf(TEXT("Failed to create cue voice %d"), Index));
			continue;
		}
		CueVoices.Add(Voice);
	}

	LoadSuitSounds();
}

UAstrosolPcmWave* UAstrosolSoundBoard::LoadOgg(const TCHAR* FileName, bool bLoop)
{
	FString Path;
	if (!FindOggPath(FileName, Path))
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard missing file"),
			TEXT("UAstrosolSoundBoard::LoadOgg"),
			FString::Printf(TEXT("Missing %s in Content/Astrosol/Audio and assets/audio"), FileName));
		return nullptr;
	}

	TArray<uint8> Compressed;
	if (!FFileHelper::LoadFileToArray(Compressed, *Path) || Compressed.Num() <= 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard missing file"),
			TEXT("UAstrosolSoundBoard::LoadOgg"),
			FString::Printf(TEXT("Could not read %s from %s"), FileName, *Path));
		return nullptr;
	}

#if WITH_OGGVORBIS
	FVorbisAudioInfo Vorbis;
	FSoundQualityInfo Quality;
	if (!Vorbis.ReadCompressedInfo(Compressed.GetData(), static_cast<uint32>(Compressed.Num()), &Quality)
		|| Quality.SampleDataSize == 0
		|| Quality.NumChannels == 0
		|| Quality.SampleRate == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard decode"),
			TEXT("UAstrosolSoundBoard::LoadOgg"),
			FString::Printf(TEXT("Could not read ogg header for %s"), FileName));
		return nullptr;
	}

	TArray<uint8> Pcm;
	Pcm.SetNumUninitialized(static_cast<int32>(Quality.SampleDataSize));
	Vorbis.ExpandFile(Pcm.GetData(), &Quality);
	// FVorbisAudioInfo::HasError is not exported from VorbisAudioDecoder.
	// Call through the base so the decode-failure log still runs.
	const ICompressedAudioInfo* CompressedInfo = &Vorbis;
	if (CompressedInfo->HasError())
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard decode"),
			TEXT("UAstrosolSoundBoard::LoadOgg"),
			FString::Printf(TEXT("Vorbis decode failed for %s"), FileName));
		return nullptr;
	}

	UAstrosolPcmWave* Wave = NewObject<UAstrosolPcmWave>(this);
	if (!Wave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard decode"),
			TEXT("UAstrosolSoundBoard::LoadOgg"),
			FString::Printf(TEXT("Failed to create a PCM wave for %s"), FileName));
		return nullptr;
	}

	Wave->InitPcm(Pcm, static_cast<int32>(Quality.NumChannels), static_cast<int32>(Quality.SampleRate), bLoop);
	return Wave;
#else
	AstrosolLogFailure(
		TEXT("AstrosolSoundBoard decode"),
		TEXT("UAstrosolSoundBoard::LoadOgg"),
		FString::Printf(TEXT("Ogg Vorbis decoder is not available for %s"), FileName));
	return nullptr;
#endif
}

bool UAstrosolSoundBoard::FindOggPath(const TCHAR* FileName, FString& OutPath) const
{
	const FString ContentPath = FPaths::ProjectContentDir() / TEXT("Astrosol/Audio") / FileName;
	if (FPaths::FileExists(ContentPath))
	{
		OutPath = ContentPath;
		return true;
	}

	const FString AssetsPath = FPaths::ProjectDir() / TEXT("assets/audio") / FileName;
	if (FPaths::FileExists(AssetsPath))
	{
		OutPath = AssetsPath;
		return true;
	}

	return false;
}

UAudioComponent* UAstrosolSoundBoard::MakePlayer(UAstrosolPcmWave* Wave, float Volume, bool bStartPlaying)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard player"),
			TEXT("UAstrosolSoundBoard::MakePlayer"),
			TEXT("Sound board has no world for an audio player"));
		return nullptr;
	}

	UAudioComponent* Player = UGameplayStatics::CreateSound2D(
		World,
		Wave,
		Volume,
		1.0f,
		0.0f,
		nullptr,
		false,
		false);
	if (!Player)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard player"),
			TEXT("UAstrosolSoundBoard::MakePlayer"),
			TEXT("CreateSound2D failed"));
		return nullptr;
	}

	Player->bAutoDestroy = false;
	Player->SetVolumeMultiplier(Volume);
	if (!bStartPlaying)
	{
		Player->Stop();
	}
	return Player;
}

void UAstrosolSoundBoard::PlayCue(UAstrosolPcmWave* Wave, const TCHAR* CueName, float Volume)
{
	if (!Wave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard cue"),
			TEXT("UAstrosolSoundBoard::PlayCue"),
			FString::Printf(TEXT("Cue %s has no loaded wave"), CueName));
		return;
	}
	if (CueVoices.Num() == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard cue"),
			TEXT("UAstrosolSoundBoard::PlayCue"),
			FString::Printf(TEXT("No cue voices are available for %s"), CueName));
		return;
	}

	UAudioComponent* Voice = CueVoices[NextCueVoice];
	NextCueVoice = (NextCueVoice + 1) % CueVoices.Num();
	if (!Voice)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard cue"),
			TEXT("UAstrosolSoundBoard::PlayCue"),
			FString::Printf(TEXT("Cue voice was missing for %s"), CueName));
		return;
	}

	Voice->Stop();
	Wave->RestartPlayback();
	Voice->SetSound(Wave);
	Voice->SetVolumeMultiplier(Volume >= 0.0f ? Volume : AstrosolSound::CueVolume());
	Voice->Play();
}

void UAstrosolSoundBoard::StopConverterBlip()
{
	if (ConverterBlipPlayer && ConverterBlipPlayer->IsPlaying())
	{
		ConverterBlipPlayer->Stop();
	}
}

void UAstrosolSoundBoard::SetLoopPlaying(
	UAudioComponent* Player,
	UAstrosolPcmWave* Wave,
	bool bActive,
	const TCHAR* LoopName)
{
	if (!Player || !Wave)
	{
		if (bActive)
		{
			AstrosolLogFailure(
				TEXT("AstrosolSoundBoard loop"),
				TEXT("UAstrosolSoundBoard::SetLoopPlaying"),
				FString::Printf(TEXT("%s loop player or wave is missing"), LoopName));
		}
		return;
	}

	if (bActive)
	{
		Player->SetVolumeMultiplier(AstrosolSound::CueVolume());
		if (!Player->IsPlaying())
		{
			Wave->RestartPlayback();
			Player->Play();
		}
	}
	else if (Player->IsPlaying())
	{
		Player->Stop();
	}
}
