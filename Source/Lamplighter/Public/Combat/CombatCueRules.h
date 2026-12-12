// LAMPLIGHTER - damage-type cue rules (VFX/SFX/camera/UI tuning).

#pragma once

#include "CoreMinimal.h"
#include "Combat/DamageTypes.h"
#include "CombatCueRules.generated.h"

/** One presentation recipe for a damage event. No gameplay state. */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FCombatCueSpec
{
	GENERATED_BODY()

	/** Flash/light colour. */
	UPROPERTY(BlueprintReadOnly, Category = "Cue")
	FLinearColor Color = FLinearColor(0.85f, 0.32f, 0.16f, 1.0f);

	/** Camera-shake scale before the user's camera-shake setting is applied. */
	UPROPERTY(BlueprintReadOnly, Category = "Cue")
	float ShakeScale = 0.5f;

	/** World flash radius in centimetres. */
	UPROPERTY(BlueprintReadOnly, Category = "Cue")
	float LightRadius = 220.0f;

	/** World flash intensity in candelas. */
	UPROPERTY(BlueprintReadOnly, Category = "Cue")
	float LightIntensity = 6000.0f;

	/** Impact core scale multiplier. */
	UPROPERTY(BlueprintReadOnly, Category = "Cue")
	float ImpactScale = 1.0f;

	/** Procedural impact volume [0, 1]. */
	UPROPERTY(BlueprintReadOnly, Category = "Cue")
	float SoundVolume = 0.65f;

	/** Procedural impact pitch multiplier. */
	UPROPERTY(BlueprintReadOnly, Category = "Cue")
	float SoundPitch = 1.0f;
};

namespace LamplighterCombat
{
	/**
	 * Presentation recipe for a damage category.
	 *
	 * Lethal hits are louder and brighter, but the category keeps its identity: physical hits
	 * stay rust/amber, fire stays orange, poison stays green, magic stays violet, drowning stays
	 * blue. Callers never branch on the type themselves.
	 */
	LAMPLIGHTER_API FCombatCueSpec MakeCueSpec(EDamageType Type, bool bLethal = false);
}
