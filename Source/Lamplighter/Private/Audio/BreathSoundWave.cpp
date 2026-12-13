#include "Audio/BreathSoundWave.h"

#include "Sound/SoundGroups.h"
UBreathSoundWave::UBreathSoundWave(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetSampleRate(22050);
	NumChannels = 1;
	Duration = 10000.0f;
	bLooping = true;
	SoundGroup = SOUNDGROUP_Default;
}

float UBreathSoundWave::NextNoise()
{
	NoiseState ^= NoiseState << 13;
	NoiseState ^= NoiseState >> 17;
	NoiseState ^= NoiseState << 5;
	return (static_cast<float>(NoiseState & 0xFFFFu) / 32767.5f) - 1.0f;
}

int32 UBreathSoundWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, const int32 NumSamples)
{
	if (NumSamples <= 0)
	{
		return 0;
	}

	const int32 SampleCount = NumSamples;
	OutAudio.SetNumUninitialized(SampleCount * static_cast<int32>(sizeof(int16)));
	int16* Out = reinterpret_cast<int16*>(OutAudio.GetData());

	const float SampleRateHz = FMath::Max(1.0f, static_cast<float>(SampleRate));
	const float CycleSeconds = 2.8f;
	const int32 CycleSamples = FMath::Max(1, FMath::RoundToInt(SampleRateHz * CycleSeconds));

	for (int32 Index = 0; Index < SampleCount; ++Index)
	{
		const int32 Local = (PhaseSamples + Index) % CycleSamples;
		const float Phase = static_cast<float>(Local) / static_cast<float>(CycleSamples);

		float Envelope = 0.0f;
		if (Phase < 0.34f)
		{
			// Inhale: a soft rise and fall through the nose.
			Envelope = FMath::Sin(PI * Phase / 0.34f) * 0.32f;
		}
		else if (Phase >= 0.42f && Phase < 0.82f)
		{
			// Exhale: lower and a little longer, with a small rasp at the end.
			const float ExhalePhase = (Phase - 0.42f) / 0.40f;
			Envelope = FMath::Sin(PI * ExhalePhase) * (0.24f + 0.05f * ExhalePhase);
		}

		const float Noise = NextNoise();
		NoiseLow += (Noise - NoiseLow) * 0.075f;
		NoiseBand += (NoiseLow - NoiseBand) * 0.22f;
		const float Band = NoiseLow - NoiseBand;

		// Subtle chest pressure under the inhale; no melody, just weight.
		const float Chest = Phase < 0.34f
			? FMath::Sin(2.0f * PI * 92.0f * static_cast<float>(Local) / SampleRateHz) * 0.035f
			: 0.0f;

		const float Modulated = (Band * 1.9f + Chest) * Envelope;
		const float Clamped = FMath::Clamp(Modulated, -0.55f, 0.55f);
		Out[Index] = static_cast<int16>(Clamped * 32767.0f);
	}

	PhaseSamples = (PhaseSamples + SampleCount) % CycleSamples;
	return SampleCount;
}
