// LAMPLIGHTER - synthesized low-stamina breathing loop.

#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "BreathSoundWave.generated.h"

/**
 * Continuous procedural breath: a soft band-limited inhale and a slightly lower exhale,
 * with a short rest between cycles. Generated on the audio render thread, so no asset and
 * no queue underrun. This is intentionally subtle: the mix should read as "winded", not as
 * a monster vocalisation.
 */
UCLASS()
class LAMPLIGHTER_API UBreathSoundWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UBreathSoundWave(const FObjectInitializer& ObjectInitializer);

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	float NextNoise();

	int32 PhaseSamples = 0;
	uint32 NoiseState = 0x9E3779B9u;
	float NoiseLow = 0.0f;
	float NoiseBand = 0.0f;
};
