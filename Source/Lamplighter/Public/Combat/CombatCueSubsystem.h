// LAMPLIGHTER - world-space combat cue execution.

#pragma once

#include "CoreMinimal.h"
#include "Combat/CombatCueRules.h"
#include "Subsystems/WorldSubsystem.h"
#include "CombatCueSubsystem.generated.h"

class USoundWaveProcedural;

/**
 * Plays the presentation side of a damage event: a short world flash and a procedural impact
 * thump. It never changes health, damage or death state; camera shake and the hit marker are
 * driven by their respective local-player/UI owners.
 */
UCLASS()
class LAMPLIGHTER_API UCombatCueSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Spawn the impact flash and sound at a world location. */
	UFUNCTION(BlueprintCallable, Category = "Combat|Cues")
	void PlayImpactCue(const FVector& Location, EDamageType DamageType, bool bLethal = false);

	/** Number of world flashes spawned (diagnostics/tests). */
	UFUNCTION(BlueprintPure, Category = "Combat|Cues")
	int32 GetImpactCueCount() const { return ImpactCueCount; }

	/** Number of procedural sounds actually queued (diagnostics/tests). */
	UFUNCTION(BlueprintPure, Category = "Combat|Cues")
	int32 GetSoundCueCount() const { return SoundCueCount; }

private:
	void PlayImpactSound(const FVector& Location, const FCombatCueSpec& Spec);

	/** Keep procedural waves alive while their audio component plays. */
	UPROPERTY()
	TArray<TObjectPtr<USoundWaveProcedural>> ActiveWaves;

	int32 ImpactCueCount = 0;
	int32 SoundCueCount = 0;
};
