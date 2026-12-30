#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolSoundBoard.generated.h"

class UAstrosolPcmWave;
class UAudioComponent;

/** Sounds of the drop pod opening. The first three loop. */
enum class EAstrosolPodSound : uint8
{
	Alarm,
	Rattle,
	Thrusters,
	Touchdown,
	HatchBlast,
	Count
};

/**
 * Quiet loop and short cues. No music.
 * Flashlight toggle calls PlayFlashlight(). Gas leak loops while the heavy
 * visor crack is showing.
 */
UCLASS()
class ASTROSOL_API UAstrosolSoundBoard : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	static UAstrosolSoundBoard* Get(const UObject* WorldContextObject);

	void PlayJump();
	void PlayLand();
	void PlayFlashlight();
	void PlayMine();
	void PlayPlace();
	void PlayDamage();
	void SetConverterLoop(bool bActive);
	void PlayConverterBlip();
	void SetGasLeakLoop(bool bActive);
	void StartBed();
	/** Starts the quiet breathing loop inside the helmet. */
	void StartBreath();

	/** Decodes the drop pod sounds ahead of the opening. */
	void LoadPodSounds();
	void StartPodSound(EAstrosolPodSound Sound, float FadeInSeconds = 0.0f);
	void StopPodSound(EAstrosolPodSound Sound, float FadeOutSeconds);
	/** Eases a playing drop pod sound to a share of its full volume. */
	void EasePodSound(EAstrosolPodSound Sound, float Share, float Seconds);
	void StopAllPodSounds();

	/** World-context helpers the flashlight and other agents can call. */
	static void PlayFlashlight(const UObject* WorldContextObject);
	static void PlayJump(const UObject* WorldContextObject);
	static void PlayLand(const UObject* WorldContextObject);
	static void PlayMine(const UObject* WorldContextObject);
	static void PlayPlace(const UObject* WorldContextObject);
	static void PlayDamage(const UObject* WorldContextObject);

	static constexpr float BedOpenVolume = 0.50f;
	static constexpr float OneShotVolume = 0.45f;
	static constexpr float PodVolume = 1.0f;
	static constexpr float BreathVolume = 0.28f;

private:
	static constexpr int32 CueVoiceCount = 4;
	static constexpr float ConverterBlipSeconds = 0.1f;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> BedWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> ConverterLoopWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> ConverterBlipWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> GasLeakWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> JumpWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> LandWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> FlashlightWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> MineWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> PlaceWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> DamageWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> BreathWave;

	UPROPERTY()
	TObjectPtr<UAudioComponent> BreathPlayer;

	UPROPERTY()
	TObjectPtr<UAudioComponent> BedPlayer;

	UPROPERTY()
	TObjectPtr<UAudioComponent> ConverterLoopPlayer;

	UPROPERTY()
	TObjectPtr<UAudioComponent> ConverterBlipPlayer;

	UPROPERTY()
	TObjectPtr<UAudioComponent> GasLeakPlayer;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> CueVoices;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> PodWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> PodPlayers;

	/** Bit per drop pod sound that is playing and not fading out. */
	uint32 PodPlaying = 0;

	int32 NextCueVoice = 0;
	bool bLoaded = false;
	FTimerHandle ConverterBlipTimer;

	void EnsureLoaded();
	void LoadAll();
	UAstrosolPcmWave* LoadOgg(const TCHAR* FileName, bool bLoop);
	bool FindOggPath(const TCHAR* FileName, FString& OutPath) const;
	UAudioComponent* MakePlayer(UAstrosolPcmWave* Wave, float Volume, bool bStartPlaying);
	void PlayCue(UAstrosolPcmWave* Wave, const TCHAR* CueName);
	void StopConverterBlip();
	void SetLoopPlaying(UAudioComponent* Player, UAstrosolPcmWave* Wave, bool bActive, const TCHAR* LoopName);
};
