#include "AstrosolPcmWave.h"

#include "Astrosol.h"

void UAstrosolPcmWave::InitPcm(const TArray<uint8>& InPcm, int32 InNumChannels, int32 InSampleRate, bool bInLoop)
{
	Pcm = InPcm;
	bLoopPlayback = bInLoop;
	CursorBytes.Set(0);

	NumChannels = FMath::Max(InNumChannels, 1);
	SetSampleRate(static_cast<uint32>(FMath::Max(InSampleRate, 1)));
	bLooping = bInLoop;
	SoundGroup = SOUNDGROUP_Default;

	const int32 BytesPerFrame = NumChannels * static_cast<int32>(sizeof(int16));
	const int32 NumFrames = BytesPerFrame > 0 ? Pcm.Num() / BytesPerFrame : 0;
	SetNumFrames(static_cast<uint32>(FMath::Max(NumFrames, 0)));

	if (bInLoop)
	{
		Duration = 10000.0f;
	}
	else if (InSampleRate > 0)
	{
		Duration = static_cast<float>(NumFrames) / static_cast<float>(InSampleRate);
	}
	else
	{
		Duration = 0.0f;
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard pcm wave"),
			TEXT("UAstrosolPcmWave::InitPcm"),
			TEXT("PCM wave sample rate was not positive"));
	}
}

void UAstrosolPcmWave::RestartPlayback()
{
	CursorBytes.Set(0);
	ResetAudio();
}

int32 UAstrosolPcmWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	const int32 PcmSampleByteSize = static_cast<int32>(sizeof(int16));
	const int32 BytesNeeded = NumSamples * PcmSampleByteSize;
	if (BytesNeeded <= 0 || Pcm.Num() <= 0)
	{
		return 0;
	}

	OutAudio.SetNumUninitialized(BytesNeeded);
	int32 BytesWritten = 0;
	int32 Cursor = CursorBytes.GetValue();

	while (BytesWritten < BytesNeeded)
	{
		if (Cursor >= Pcm.Num())
		{
			if (!bLoopPlayback)
			{
				break;
			}
			Cursor = 0;
		}

		const int32 RemainingClip = Pcm.Num() - Cursor;
		const int32 RemainingOut = BytesNeeded - BytesWritten;
		const int32 CopyBytes = FMath::Min(RemainingClip, RemainingOut);
		if (CopyBytes <= 0)
		{
			break;
		}

		FMemory::Memcpy(OutAudio.GetData() + BytesWritten, Pcm.GetData() + Cursor, CopyBytes);
		BytesWritten += CopyBytes;
		Cursor += CopyBytes;
	}

	if (BytesWritten < BytesNeeded)
	{
		FMemory::Memzero(OutAudio.GetData() + BytesWritten, BytesNeeded - BytesWritten);
	}

	CursorBytes.Set(Cursor);
	return BytesNeeded / PcmSampleByteSize;
}
