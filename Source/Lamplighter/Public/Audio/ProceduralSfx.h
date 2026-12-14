// LAMPLIGHTER - procedural gameplay sound design (no imported audio assets).
//
// Every cue is synthesised from a small value-only specification so the rules are testable and
// the game has audible feedback without shipping WAV assets. The DSP lives in the audio
// subsystem; this file owns the cue table and the material/footstep/ambience mapping.

#pragma once

#include "CoreMinimal.h"

/** Gameplay cue families. Keep this list small; one cue can cover several block materials. */
enum class ELamplighterSfx : uint8
{
	BlockBreakStone,
	BlockBreakWood,
	BlockBreakSoft,
	BlockBreakGlass,
	BlockPlaceStone,
	BlockPlaceWood,
	BlockPlaceSoft,
	FootstepStone,
	FootstepWood,
	FootstepSoft,
	Pickup,
	MobGroan,
	MobAttack,
	MobDeath,
	AngelGrind,
	PlayerHurt,
	UiClick,
	AmbienceDay,
	AmbienceNight,
	AmbienceUnderground
};

/** Value-only synthesis recipe. All times are seconds, frequencies in Hz. */
struct FLamplighterSfxSpec
{
	float Duration = 0.2f;
	float StartFrequency = 220.0f;
	float EndFrequency = 90.0f;
	float NoiseAmount = 0.25f;
	float Volume = 0.6f;
	float PitchVariation = 0.06f;

	/** A short second sine after the first, used by the pickup blip. */
	float SecondFrequency = 0.0f;

	/** Slow amplitude modulation depth for ambience beds. */
	float TremoloDepth = 0.0f;
	float TremoloRate = 0.0f;
};

namespace LamplighterAudio
{
	/** Deterministic recipe for a cue; Variant shifts pitch/noise within a small range. */
	LAMPLIGHTER_API FLamplighterSfxSpec GetSfxSpec(ELamplighterSfx Sfx, int32 Variant);

	/** Material family for a block id. */
	LAMPLIGHTER_API ELamplighterSfx BreakCueForBlock(uint8 BlockID, int32 Variant = 0);
	LAMPLIGHTER_API ELamplighterSfx PlaceCueForBlock(uint8 BlockID);
	LAMPLIGHTER_API ELamplighterSfx FootstepCueForBlock(uint8 BlockID);

	/** Seconds between footsteps at the given horizontal speed (cm/s). */
	LAMPLIGHTER_API float GetFootstepInterval(float Speed);

	/** Pick a bed from the clock and whether the player is below the surface. */
	LAMPLIGHTER_API ELamplighterSfx AmbienceFor(float NormalizedTimeOfDay, bool bUnderground, int32 Variant);

	/** Pitch multiplier for a cue variant (0.94..1.06), used by one-shots. */
	LAMPLIGHTER_API float GetVariantPitch(int32 Variant, float Variation);
}
