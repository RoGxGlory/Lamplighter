#include "Audio/GameplayAudioSubsystem.h"

#include "Audio/ProceduralSfx.h"
#include "Components/AudioComponent.h"
#include "DayNightCycleSystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundGroups.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"
#include "UI/LamplighterUIStyle.h"
#include "UI/SubtitleSubsystem.h"
#include "WorldGenerator.h"

namespace
{
	constexpr int32 SampleRate = 44100;
	constexpr float AmbienceMinSeconds = 14.0f;
	constexpr float AmbienceMaxSeconds = 26.0f;
}

bool UGameplayAudioSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UGameplayAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (InWorld.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	for (TActorIterator<AWorldGenerator> It(&InWorld); It; ++It)
	{
		Generator = *It;
		break;
	}

	if (AWorldGenerator* Gen = Generator.Get())
	{
		Gen->OnBlockMiningCompleted.RemoveDynamic(this, &UGameplayAudioSubsystem::HandleBlockMined);
		Gen->OnBlockMiningCompleted.AddDynamic(this, &UGameplayAudioSubsystem::HandleBlockMined);
		Gen->OnBlockPlaced.RemoveDynamic(this, &UGameplayAudioSubsystem::HandleBlockPlaced);
		Gen->OnBlockPlaced.AddDynamic(this, &UGameplayAudioSubsystem::HandleBlockPlaced);
	}

	// Stagger the first bed so it does not stack with the loading screen.
	InWorld.GetTimerManager().SetTimer(
		AmbienceTimer,
		this,
		&UGameplayAudioSubsystem::PlayAmbientBed,
		9.0f,
		false);
}

void UGameplayAudioSubsystem::Deinitialize()
{
	if (AWorldGenerator* Gen = Generator.Get())
	{
		Gen->OnBlockMiningCompleted.RemoveDynamic(this, &UGameplayAudioSubsystem::HandleBlockMined);
		Gen->OnBlockPlaced.RemoveDynamic(this, &UGameplayAudioSubsystem::HandleBlockPlaced);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AmbienceTimer);
	}
	ActiveWaves.Reset();
	Super::Deinitialize();
}

TStatId UGameplayAudioSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGameplayAudioSubsystem, STATGROUP_Tickables);
}

void UGameplayAudioSubsystem::Tick(const float DeltaTime)
{
	++TickCount;
	UpdateFootsteps(DeltaTime);
}

USoundWaveProcedural* UGameplayAudioSubsystem::BuildWave(
	const FLamplighterSfxSpec& Spec,
	const int32 Variant)
{
	const int32 NumSamples = FMath::Max(1, FMath::RoundToInt(SampleRate * Spec.Duration));
	TArray<int16> PCM;
	PCM.SetNumUninitialized(NumSamples);

	FRandomStream Noise(Variant * 7919 + 17);
	float Phase = 0.0f;
	float SecondPhase = 0.0f;
	float FilteredNoise = 0.0f;
	const bool bAmbience = Spec.Duration > 1.5f;

	for (int32 Index = 0; Index < NumSamples; ++Index)
	{
		const float Time = static_cast<float>(Index) / SampleRate;
		const float Progress = FMath::Clamp(Time / Spec.Duration, 0.0f, 1.0f);
		const float Frequency = FMath::Lerp(Spec.StartFrequency, Spec.EndFrequency, Progress);
		Phase += 2.0f * PI * Frequency / SampleRate;

		float Envelope;
		if (bAmbience)
		{
			Envelope = FMath::Sin(PI * Progress);
		}
		else
		{
			Envelope = FMath::Exp(-Time * (5.0f / Spec.Duration));
			Envelope *= FMath::Min(1.0f, Time / 0.004f);
		}

		const float RawNoise = Noise.FRandRange(-1.0f, 1.0f);
		FilteredNoise = bAmbience
			? FMath::Lerp(FilteredNoise, RawNoise, 0.045f) * 3.2f
			: RawNoise;

		float Sample = FMath::Sin(Phase) * (1.0f - Spec.NoiseAmount * 0.7f)
			+ FilteredNoise * Spec.NoiseAmount;
		if (Spec.SecondFrequency > 0.0f)
		{
			SecondPhase += 2.0f * PI * Spec.SecondFrequency / SampleRate;
			Sample += FMath::Sin(SecondPhase) * 0.35f * (1.0f - Progress);
		}
		if (Spec.TremoloDepth > 0.0f)
		{
			Sample *= 1.0f - Spec.TremoloDepth * 0.5f
				* (1.0f + FMath::Sin(2.0f * PI * Spec.TremoloRate * Time));
		}

		Sample = FMath::Clamp(Sample * Envelope * Spec.Volume, -1.0f, 1.0f);
		PCM[Index] = static_cast<int16>(Sample * 32767.0f);
	}

	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(SampleRate);
	Wave->NumChannels = 1;
	Wave->Duration = Spec.Duration;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()), PCM.Num() * sizeof(int16));
	return Wave;
}

void UGameplayAudioSubsystem::PlaySfx(
	const ELamplighterSfx Sfx,
	const FVector& Location,
	const float VolumeScale,
	const int32 Variant)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer
		|| !GEngine || !GEngine->GetMainAudioDevice())
	{
		return;
	}

	const int32 ChosenVariant = Variant == INDEX_NONE ? FMath::Rand() : Variant;
	const FLamplighterSfxSpec Spec = LamplighterAudio::GetSfxSpec(Sfx, ChosenVariant);
	USoundWaveProcedural* Wave = BuildWave(Spec, ChosenVariant);
	if (!Wave)
	{
		return;
	}

	if (UGameplayStatics::SpawnSoundAtLocation(
		World,
		Wave,
		Location,
		FRotator::ZeroRotator,
		Spec.Volume * VolumeScale))
	{
		++SfxCount;
		ActiveWaves.Add(Wave);
		if (ActiveWaves.Num() > 48)
		{
			ActiveWaves.RemoveAt(0);
		}
	}
}

void UGameplayAudioSubsystem::PlaySfx2D(
	const ELamplighterSfx Sfx,
	const float VolumeScale,
	const int32 Variant)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer
		|| !GEngine || !GEngine->GetMainAudioDevice())
	{
		return;
	}

	const int32 ChosenVariant = Variant == INDEX_NONE ? FMath::Rand() : Variant;
	const FLamplighterSfxSpec Spec = LamplighterAudio::GetSfxSpec(Sfx, ChosenVariant);
	USoundWaveProcedural* Wave = BuildWave(Spec, ChosenVariant);
	if (!Wave)
	{
		return;
	}

	if (UGameplayStatics::SpawnSound2D(World, Wave, Spec.Volume * VolumeScale))
	{
		++SfxCount;
		ActiveWaves.Add(Wave);
		if (ActiveWaves.Num() > 48)
		{
			ActiveWaves.RemoveAt(0);
		}
	}
}

void UGameplayAudioSubsystem::PlayPickup(const FVector& Location)
{
	PlaySfx(ELamplighterSfx::Pickup, Location, 1.0f);
	if (USubtitleSubsystem* Subtitles = USubtitleSubsystem::Get(this))
	{
		Subtitles->ShowSubtitle(
			NSLOCTEXT("LamplighterSubtitles", "PickupSpeaker", "RAMASSAGE"),
			NSLOCTEXT("LamplighterSubtitles", "PickupLine", "Objet récupéré."),
			2.5f,
			LamplighterUI::Sodium());
	}
}

void UGameplayAudioSubsystem::ShowMobSubtitle(
	const EMobType Type,
	const bool bAttack,
	const bool bDeath)
{
	// Attack grunts are frequent; subtitle the presence/aggro and death beats only.
	if (bAttack)
	{
		return;
	}

	FText Speaker;
	FText Line;
	switch (Type)
	{
	case EMobType::RockElemental:
		Speaker = NSLOCTEXT("LamplighterSubtitles", "RockSpeaker", "ROCK ELEMENTAL");
		Line = bDeath
			? NSLOCTEXT("LamplighterSubtitles", "RockDeath", "La pierre se fend et s'effondre.")
			: NSLOCTEXT("LamplighterSubtitles", "RockLine", "Un raclement lourd, tout proche.");
		break;
	case EMobType::Spider:
		Speaker = NSLOCTEXT("LamplighterSubtitles", "SpiderSpeaker", "SPIDER");
		Line = bDeath
			? NSLOCTEXT("LamplighterSubtitles", "SpiderDeath", "Un cliquetis s'éteint.")
			: NSLOCTEXT("LamplighterSubtitles", "SpiderLine", "Des pattes courent dans le noir.");
		break;
	case EMobType::EyeElemental:
		Speaker = NSLOCTEXT("LamplighterSubtitles", "EyeSpeaker", "EYE ELEMENTAL");
		Line = bDeath
			? NSLOCTEXT("LamplighterSubtitles", "EyeDeath", "Le bourdonnement cesse.")
			: NSLOCTEXT("LamplighterSubtitles", "EyeLine", "Un bourdonnement monte.");
		break;
	case EMobType::Creeper:
		Speaker = NSLOCTEXT("LamplighterSubtitles", "CreeperSpeaker", "CREEPER");
		Line = bDeath
			? NSLOCTEXT("LamplighterSubtitles", "CreeperDeath", "L'explosion retombe.")
			: NSLOCTEXT("LamplighterSubtitles", "CreeperLine", "Une mèche siffle.");
		break;
	case EMobType::WeepingAngel:
		Speaker = NSLOCTEXT("LamplighterSubtitles", "AngelSpeaker", "ANGE");
		Line = bDeath
			? NSLOCTEXT("LamplighterSubtitles", "AngelDeath", "La statue se brise.")
			: NSLOCTEXT("LamplighterSubtitles", "AngelLine", "Un raclement de pierre derrière vous.");
		break;
	default:
		return;
	}

	if (USubtitleSubsystem* Subtitles = USubtitleSubsystem::Get(this))
	{
		Subtitles->ShowSubtitle(Speaker, Line, 3.5f, LamplighterUI::Sodium());
	}
}

void UGameplayAudioSubsystem::PlayMobVocal(
	const FVector& Location,
	const EMobType Type,
	const bool bAttack,
	const bool bDeath)
{
	PlaySfx(
		bDeath ? ELamplighterSfx::MobDeath : (bAttack ? ELamplighterSfx::MobAttack : ELamplighterSfx::MobGroan),
		Location,
		1.0f);
	ShowMobSubtitle(Type, bAttack, bDeath);
}

void UGameplayAudioSubsystem::PlayAngelGrind(const FVector& Location)
{
	PlaySfx(ELamplighterSfx::AngelGrind, Location, 1.0f);
	if (USubtitleSubsystem* Subtitles = USubtitleSubsystem::Get(this))
	{
		Subtitles->ShowSubtitle(
			NSLOCTEXT("LamplighterSubtitles", "AngelSpeaker", "ANGE"),
			NSLOCTEXT("LamplighterSubtitles", "AngelLine", "Un raclement de pierre derrière vous."),
			3.5f,
			LamplighterUI::Sodium());
	}
}

void UGameplayAudioSubsystem::PlayPlayerHurt()
{
	PlaySfx2D(ELamplighterSfx::PlayerHurt, 0.65f);
}

void UGameplayAudioSubsystem::PlayUiClick()
{
	PlaySfx2D(ELamplighterSfx::UiClick, 0.7f);
}

void UGameplayAudioSubsystem::HandleBlockMined(const FIntVector& VoxelCoord, const uint8 BlockID)
{
	AWorldGenerator* Gen = Generator.Get();
	if (!Gen)
	{
		return;
	}
	const float Scale = Gen->GetBlockScale();
	const FVector Location(
		(VoxelCoord.X + 0.5f) * Scale,
		(VoxelCoord.Y + 0.5f) * Scale,
		(VoxelCoord.Z + 0.5f) * Scale);
	PlaySfx(LamplighterAudio::BreakCueForBlock(BlockID), Location, 1.0f);
}

void UGameplayAudioSubsystem::HandleBlockPlaced(
	const FIntVector VoxelCoord,
	const uint8 BlockID,
	const uint8 Meta)
{
	AWorldGenerator* Gen = Generator.Get();
	if (!Gen)
	{
		return;
	}
	const float Scale = Gen->GetBlockScale();
	const FVector Location(
		(VoxelCoord.X + 0.5f) * Scale,
		(VoxelCoord.Y + 0.5f) * Scale,
		(VoxelCoord.Z + 0.5f) * Scale);
	PlaySfx(LamplighterAudio::PlaceCueForBlock(BlockID), Location, 1.0f);
}

uint8 UGameplayAudioSubsystem::BlockUnderPlayer(const APawn* Pawn) const
{
	AWorldGenerator* Gen = Generator.Get();
	if (!Pawn || !Gen)
	{
		return 0;
	}

	FVector Sample = Pawn->GetActorLocation() - FVector(0.0f, 0.0f, 105.0f);
	int32 VX = 0, VY = 0, VZ = 0;
	Gen->WorldLocationToVoxelCoord(Sample, VX, VY, VZ);

	uint8 BlockID = 0;
	if (Gen->GetVoxelAt(VX, VY, VZ, BlockID) && BlockID != 0)
	{
		return BlockID;
	}

	Sample.Z -= 80.0f;
	Gen->WorldLocationToVoxelCoord(Sample, VX, VY, VZ);
	return Gen->GetVoxelAt(VX, VY, VZ, BlockID) ? BlockID : 0;
}

void UGameplayAudioSubsystem::UpdateFootsteps(const float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || !PC->IsLocalController())
	{
		return;
	}

	const UCharacterMovementComponent* Movement =
		Pawn->FindComponentByClass<UCharacterMovementComponent>();
	if (!Movement || !Movement->IsMovingOnGround())
	{
		FootstepAccumulator = 0.0f;
		return;
	}

	const float Speed = Pawn->GetVelocity().Size2D();
	if (Speed < 5.0f)
	{
		return;
	}

	FootstepAccumulator += DeltaTime;
	const float Interval = LamplighterAudio::GetFootstepInterval(Speed);
	if (FootstepAccumulator < Interval)
	{
		return;
	}
	FootstepAccumulator = 0.0f;

	const uint8 BlockID = BlockUnderPlayer(Pawn);
	const FVector Feet = Pawn->GetActorLocation() - FVector(0.0f, 0.0f, 95.0f);
	PlaySfx(
		LamplighterAudio::FootstepCueForBlock(BlockID),
		Feet,
		0.85f,
		bLeftFoot ? 1 : 2);
	bLeftFoot = !bLeftFoot;
	++FootstepCount;
}

void UGameplayAudioSubsystem::PlayAmbientBed()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	AWorldGenerator* Gen = Generator.Get();
	if (!Pawn || !Gen)
	{
		ScheduleNextAmbience();
		return;
	}

	int32 PX = 0, PY = 0, PZ = 0;
	Gen->WorldLocationToVoxelCoord(Pawn->GetActorLocation(), PX, PY, PZ);
	const int32 Height = Gen->GetHeightAtVoxel(PX, PY);
	const bool bUnderground = Height >= 0 && PZ < Height - 2;

	float TimeOfDay = 0.25f;
	if (const UDayNightCycleSystem* Clock = Gen->FindComponentByClass<UDayNightCycleSystem>())
	{
		TimeOfDay = Clock->TimeOfDay;
	}

	const ELamplighterSfx Cue = LamplighterAudio::AmbienceFor(TimeOfDay, bUnderground, AmbientCount);
	PlaySfx(Cue, Pawn->GetActorLocation(), 1.0f, AmbientCount);
	++AmbientCount;
	ScheduleNextAmbience();
}

void UGameplayAudioSubsystem::ScheduleNextAmbience()
{
	if (UWorld* World = GetWorld())
	{
		const float Delay = FMath::FRandRange(AmbienceMinSeconds, AmbienceMaxSeconds);
		World->GetTimerManager().SetTimer(
			AmbienceTimer,
			this,
			&UGameplayAudioSubsystem::PlayAmbientBed,
			Delay,
			false);
	}
}

UGameplayAudioSubsystem* UGameplayAudioSubsystem::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	if (const UWorld* World = WorldContext->GetWorld())
	{
		return World->GetSubsystem<UGameplayAudioSubsystem>();
	}
	return nullptr;
}
