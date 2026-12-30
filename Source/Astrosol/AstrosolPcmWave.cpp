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

void UAstrosolPcmWave::AddLoopGap(float GapShare)
{
	const int32 Channels = FMath::Max(NumChannels, 1);
	const int32 BytesPerFrame = Channels * static_cast<int32>(sizeof(int16));
	const int32 NumFrames = Pcm.Num() / BytesPerFrame;
	const int16* Samples = reinterpret_cast<const int16*>(Pcm.GetData());

	int32 Peak = 0;
	for (int32 Index = 0; Index < NumFrames * Channels; ++Index)
	{
		Peak = FMath::Max(Peak, FMath::Abs(static_cast<int32>(Samples[Index])));
	}
	if (Peak == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard pcm wave"),
			TEXT("UAstrosolPcmWave::AddLoopGap"),
			TEXT("The clip is silent, so no gap was added"));
		return;
	}

	// Anything 40 dB under the peak counts as silence.
	const int32 Floor = FMath::Max(Peak / 100, 1);
	auto IsAudible = [&](int32 Frame)
	{
		for (int32 Channel = 0; Channel < Channels; ++Channel)
		{
			if (FMath::Abs(static_cast<int32>(Samples[Frame * Channels + Channel])) >= Floor)
			{
				return true;
			}
		}
		return false;
	};
	int32 First = 0;
	while (First < NumFrames - 1 && !IsAudible(First))
	{
		++First;
	}
	int32 Last = NumFrames - 1;
	while (Last > First && !IsAudible(Last))
	{
		--Last;
	}

	const int32 SoundFrames = Last - First + 1;
	const int32 GapFrames = FMath::Max(FMath::RoundToInt(SoundFrames * FMath::Max(GapShare, 0.0f)), 0);
	TArray<uint8> Gapped;
	Gapped.SetNumZeroed((SoundFrames + GapFrames) * BytesPerFrame);
	FMemory::Memcpy(Gapped.GetData(), Pcm.GetData() + First * BytesPerFrame, SoundFrames * BytesPerFrame);
	Pcm = MoveTemp(Gapped);
	CursorBytes.Set(0);
	SetNumFrames(static_cast<uint32>(SoundFrames + GapFrames));
}

UAstrosolPcmWave* UAstrosolPcmWave::MakeStereoPanned(UObject* Outer, float LeftGain, float RightGain) const
{
	const int32 Channels = FMath::Max(NumChannels, 1);
	const int32 BytesPerFrame = Channels * static_cast<int32>(sizeof(int16));
	const int32 NumFrames = BytesPerFrame > 0 ? Pcm.Num() / BytesPerFrame : 0;
	if (!Outer || NumFrames <= 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard pcm pan"),
			TEXT("UAstrosolPcmWave::MakeStereoPanned"),
			TEXT("Cannot pan an empty PCM wave"));
		return nullptr;
	}

	const int16* In = reinterpret_cast<const int16*>(Pcm.GetData());
	TArray<uint8> Stereo;
	Stereo.SetNumUninitialized(NumFrames * 2 * static_cast<int32>(sizeof(int16)));
	int16* Out = reinterpret_cast<int16*>(Stereo.GetData());
	const float Left = FMath::Clamp(LeftGain, 0.0f, 4.0f);
	const float Right = FMath::Clamp(RightGain, 0.0f, 4.0f);

	auto Scale = [](int32 Sample, float Gain) -> int16
	{
		const int32 Scaled = FMath::RoundToInt(static_cast<float>(Sample) * Gain);
		return static_cast<int16>(FMath::Clamp(Scaled, -32768, 32767));
	};

	for (int32 Frame = 0; Frame < NumFrames; ++Frame)
	{
		const int32 LeftSample = In[Frame * Channels];
		const int32 RightSample = Channels > 1 ? In[Frame * Channels + 1] : LeftSample;
		Out[Frame * 2] = Scale(LeftSample, Left);
		Out[Frame * 2 + 1] = Scale(RightSample, Right);
	}

	UAstrosolPcmWave* Wave = NewObject<UAstrosolPcmWave>(Outer);
	if (!Wave)
	{
		AstrosolLogFailure(
			TEXT("AstrosolSoundBoard pcm pan"),
			TEXT("UAstrosolPcmWave::MakeStereoPanned"),
			TEXT("Failed to create a panned PCM wave"));
		return nullptr;
	}

	Wave->InitPcm(Stereo, 2, SampleRate, bLoopPlayback);
	return Wave;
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
