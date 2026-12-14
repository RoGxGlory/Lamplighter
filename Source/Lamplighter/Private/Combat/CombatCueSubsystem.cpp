#include "Combat/CombatCueSubsystem.h"

#include "Combat/HitCueActor.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundGroups.h"
#include "Sound/SoundWaveProcedural.h"
#include "UI/GameSettingsSubsystem.h"
#include "UI/LamplighterUIStyle.h"

void UCombatCueSubsystem::PlayImpactCue(
	const FVector& Location,
	const EDamageType DamageType,
	const bool bLethal)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FCombatCueSpec Spec = LamplighterCombat::MakeCueSpec(DamageType, bLethal);
	FCombatCueSpec PresentationSpec = Spec;
	if (const UGameInstance* GameInstance = World->GetGameInstance())
	{
		if (const UGameSettingsSubsystem* Settings =
			GameInstance->GetSubsystem<UGameSettingsSubsystem>())
		{
			PresentationSpec.Color = LamplighterUI::CriticalIndicatorColor(
				Spec.Color, Settings->GetColourblindMode());
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHitCueActor* Cue = World->SpawnActor<AHitCueActor>(
		AHitCueActor::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams))
	{
		Cue->InitializeCue(PresentationSpec);
		++ImpactCueCount;
	}

	PlayImpactSound(Location, Spec);
}

void UCombatCueSubsystem::PlayImpactSound(const FVector& Location, const FCombatCueSpec& Spec)
{
	// NullRHI/headless runs may have no audio device; the world flash still works.
	if (!GEngine || !GEngine->GetMainAudioDevice() || !GetWorld())
	{
		return;
	}

	constexpr int32 SampleRate = 44100;
	constexpr float Duration = 0.16f;
	const int32 NumSamples = FMath::Max(1, FMath::RoundToInt(SampleRate * Duration));

	// A short downward-swept thump with a noise click: reads as an impact without an asset.
	TArray<int16> PCM;
	PCM.SetNumUninitialized(NumSamples);
	FRandomStream Noise(FMath::Rand());
	float Phase = 0.0f;
	for (int32 Index = 0; Index < NumSamples; ++Index)
	{
		const float Time = static_cast<float>(Index) / SampleRate;
		const float Envelope = FMath::Exp(-Time * 34.0f);
		const float Frequency = FMath::Lerp(190.0f, 65.0f, Time / Duration);
		Phase += 2.0f * PI * Frequency / SampleRate;
		const float Tone = FMath::Sin(Phase) * 0.7f;
		const float Click = Noise.FRandRange(-1.0f, 1.0f) * FMath::Exp(-Time * 90.0f) * 0.35f;
		const float Sample = FMath::Clamp((Tone + Click) * Envelope * 0.75f, -1.0f, 1.0f);
		PCM[Index] = static_cast<int16>(Sample * 32767.0f);
	}

	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(SampleRate);
	Wave->NumChannels = 1;
	Wave->Duration = Duration;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(
		reinterpret_cast<const uint8*>(PCM.GetData()),
		PCM.Num() * sizeof(int16));

	UAudioComponent* Audio = UGameplayStatics::SpawnSoundAtLocation(
		GetWorld(),
		Wave,
		Location,
		FRotator::ZeroRotator,
		Spec.SoundVolume,
		Spec.SoundPitch);
	if (!Audio)
	{
		return;
	}

	++SoundCueCount;
	ActiveWaves.Add(Wave);
	if (ActiveWaves.Num() > 16)
	{
		ActiveWaves.RemoveAt(0);
	}
}
