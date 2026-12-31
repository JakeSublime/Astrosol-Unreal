#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolSoundBoard.generated.h"

class AAstrosolCharacter;
class UAstrosolPcmWave;
class UAudioComponent;

/** Sounds of the drop pod opening, from assets/audio/pod-sounds. The first three loop. */
enum class EAstrosolPodSound : uint8
{
	Alarm,
	Rattle,
	Thrusters,
	Touchdown,
	HatchBlast,
	Fall,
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

	// Suit sounds. These live in AstrosolSuitSounds.cpp.
	/** Picks breathing, radiation, body cues, and alarms. Called on the 0.25 s UI timer. */
	void UpdateSuitSounds(const AAstrosolCharacter& Character);
	/** Measures how fast the head turns, for the fabric rub. Called every frame. */
	void TrackHeadTurn(const FRotator& Look, float DeltaSeconds, bool bActive);
	void PlaySunshade(bool bDown);
	void PlaySuitClick();
	void PlayUiClick();
	void PlayInventory(bool bOpen);
	void PlayFootstep(bool bLeft);
	/** 1 is full thrust, a smaller share is air steering, 0 stops the loop. */
	void SetJumpJetSound(float Share);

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
	static constexpr float BreathVolume = 0.20f;
	static constexpr float SuitHumVolume = 0.25f;
	static constexpr float GasLeakVolume = 0.45f;

private:
	static constexpr int32 CueVoiceCount = 4;
	static constexpr int32 FootstepVoiceCount = 3;
	static constexpr int32 SuitCueVoiceCount = 1;
	static constexpr int32 BreathLoopCount = 3;
	static constexpr int32 RadiationLoopCount = 2;
	static constexpr int32 AlarmLevelCount = 3;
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
	void PlayCue(UAstrosolPcmWave* Wave, const TCHAR* CueName, float Volume = -1.0f);
	void StopConverterBlip();
	void SetLoopPlaying(UAudioComponent* Player, UAstrosolPcmWave* Wave, bool bActive, const TCHAR* LoopName);

	// Suit sounds. Loaded and stopped from LoadAll and Deinitialize.
	void LoadSuitSounds();
	void StopSuitSounds();
	void StartSuitHum();
	void PlaySunshadeNow();
	void PlaySuitWave(UAstrosolPcmWave* Wave, float Volume, TArray<TObjectPtr<UAudioComponent>>& Voices, int32& NextVoice, const TCHAR* CueName);
	void StartFadedLoop(UAudioComponent* Player, UAstrosolPcmWave* Wave, float Volume, float FadeSeconds, uint8& PlayingBit, uint8 Bit);
	void StopFadedLoop(UAudioComponent* Player, float FadeSeconds, uint8& PlayingBit, uint8 Bit);
	void LoadOggFolder(const TCHAR* Folder, bool bLoop, TArray<TObjectPtr<UAstrosolPcmWave>>& OutWaves);
	float SuitVolume(const TCHAR* Key, float Fallback) const;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> BreathWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> BreathPlayers;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> SuitHumWave;

	UPROPERTY()
	TObjectPtr<UAudioComponent> SuitHumPlayer;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> SunshadeDownWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> SunshadeUpWave;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> SunshadeVoices;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> FabricWaves;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> InventoryOpenWave;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> InventoryCloseWave;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> InventoryVoices;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> FabricVoices;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> ClickWave;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> ClickVoices;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> RadiationWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> RadiationPlayers;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> JumpJetWave;

	UPROPERTY()
	TObjectPtr<UAudioComponent> JumpJetPlayer;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> GruntWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> GruntVoices;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> HungerWave;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> HungerVoices;

	UPROPERTY()
	TObjectPtr<UAstrosolPcmWave> DryMouthWave;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> DryMouthVoices;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> FootstepLeftWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> FootstepRightWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> FootstepVoices;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolPcmWave>> AlarmWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> AlarmVoices;

	FTimerHandle SunshadeTimer;
	uint8 BreathPlaying = 0;
	uint8 RadiationPlaying = 0;
	int32 CurrentBreath = INDEX_NONE;
	int32 CurrentRadiation = INDEX_NONE;
	int32 NextSunshadeVoice = 0;
	int32 NextFabricVoice = 0;
	int32 LastFabricIndex = INDEX_NONE;
	int32 NextInventoryVoice = 0;
	int32 NextClickVoice = 0;
	int32 NextGruntVoice = 0;
	int32 NextHungerVoice = 0;
	int32 NextDryMouthVoice = 0;
	int32 NextFootstepVoice = 0;
	int32 NextAlarmVoice = 0;
	int32 LastGruntIndex = INDEX_NONE;
	int32 LastFootstepIndex = INDEX_NONE;
	bool bSuitSoundsLoaded = false;
	bool bSunshadeDown = false;
	bool bJumpJetPlaying = false;
	bool bHumCut = false;
	bool bHeadTracking = false;
	bool bWasLowHealth = false;
	bool bWasHungry = false;
	bool bWasThirsty = false;
	float JumpJetShare = 0.0f;
	float HeadYaw = 0.0f;
	float HeadPitch = 0.0f;
	float HeadSpeed = 0.0f;
	double LastSuitSoundTime = -1.0;
	double LaboredUntil = 0.0;
	double LastFabricTime = -100.0;
	double NextGruntTime = 0.0;
	double NextHungerTime = 0.0;
	double NextThirstTime = 0.0;
	double LastAlarmPlayTime = -100.0;
	uint8 LastStatAlarm[9] = {};
	double LastStatRiseTime[9] = { -100.0, -100.0, -100.0, -100.0, -100.0, -100.0, -100.0, -100.0, -100.0 };
	TMap<TWeakObjectPtr<UAudioComponent>, FTimerHandle> VoiceStops;
};
