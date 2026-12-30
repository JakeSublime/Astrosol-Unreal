#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "AstrosolPcmWave.generated.h"

/**
 * Runtime PCM wave decoded from an imported ogg. Looping waves wrap in the
 * audio callback so the bed and converter loops do not need a frame tick.
 */
UCLASS()
class ASTROSOL_API UAstrosolPcmWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	void InitPcm(const TArray<uint8>& InPcm, int32 InNumChannels, int32 InSampleRate, bool bInLoop);
	void RestartPlayback();
	/**
	 * Cuts the silence around the clip and follows it with silence GapShare times
	 * as long as the sound itself. Call before the wave plays.
	 */
	void AddLoopGap(float GapShare);
	/**
	 * Builds a stereo copy with a gain on each channel. Mono sources are copied
	 * to both ears first. Call before the new wave plays.
	 */
	UAstrosolPcmWave* MakeStereoPanned(UObject* Outer, float LeftGain, float RightGain) const;

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	TArray<uint8> Pcm;
	FThreadSafeCounter CursorBytes;
	bool bLoopPlayback = false;
};
