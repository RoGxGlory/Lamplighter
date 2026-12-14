// LAMPLIGHTER - procedural gameplay audio (AUDIO-01/02 v1).
//
// No imported audio assets: every cue is synthesised from the value-only recipes in
// ProceduralSfx.h. The subsystem binds to world events (block break/place) and ticks footsteps
// for the local player, then schedules low-volume ambience beds. It is cosmetic only and no-ops
// on dedicated servers / headless runs.

#pragma once

#include "CoreMinimal.h"
#include "Audio/ProceduralSfx.h"
#include "MobTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameplayAudioSubsystem.generated.h"

class AWorldGenerator;
class USoundWaveProcedural;

UCLASS()
class LAMPLIGHTER_API UGameplayAudioSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

	/** Play a positional cue. Variant -1 picks a random deterministic variation. */
	void PlaySfx(ELamplighterSfx Sfx, const FVector& Location, float VolumeScale = 1.0f, int32 Variant = INDEX_NONE);

	/** Play a UI/2D cue. */
	void PlaySfx2D(ELamplighterSfx Sfx, float VolumeScale = 1.0f, int32 Variant = INDEX_NONE);

	void PlayPickup(const FVector& Location);
	void PlayMobVocal(const FVector& Location, EMobType Type, bool bAttack, bool bDeath);
	void PlayAngelGrind(const FVector& Location);
	void PlayPlayerHurt();
	void PlayUiClick();

	/** Diagnostics used by automation and the bench. */
	UFUNCTION(BlueprintPure, Category = "Audio")
	int32 GetSfxCount() const { return SfxCount; }
	UFUNCTION(BlueprintPure, Category = "Audio")
	int32 GetFootstepCount() const { return FootstepCount; }
	UFUNCTION(BlueprintPure, Category = "Audio")
	int32 GetAmbientCount() const { return AmbientCount; }
	UFUNCTION(BlueprintPure, Category = "Audio")
	int32 GetTickCount() const { return TickCount; }

	static UGameplayAudioSubsystem* Get(const UObject* WorldContext);

private:
	UFUNCTION()
	void HandleBlockMined(const FIntVector& VoxelCoord, uint8 BlockID);

	UFUNCTION()
	void HandleBlockPlaced(FIntVector VoxelCoord, uint8 BlockID, uint8 Meta);

	void UpdateFootsteps(float DeltaTime);
	void PlayAmbientBed();
	void ScheduleNextAmbience();
	uint8 BlockUnderPlayer(const APawn* Pawn) const;

	USoundWaveProcedural* BuildWave(const FLamplighterSfxSpec& Spec, int32 Variant);
	void ShowMobSubtitle(EMobType Type, bool bAttack, bool bDeath);

	UPROPERTY()
	TArray<TObjectPtr<USoundWaveProcedural>> ActiveWaves;

	TWeakObjectPtr<AWorldGenerator> Generator;
	FTimerHandle AmbienceTimer;
	float FootstepAccumulator = 0.0f;
	bool bLeftFoot = false;
	int32 SfxCount = 0;
	int32 FootstepCount = 0;
	int32 AmbientCount = 0;
	int32 TickCount = 0;
};
