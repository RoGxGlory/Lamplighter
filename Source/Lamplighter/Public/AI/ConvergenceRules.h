// LAMPLIGHTER - pure Angel convergence rules.

#pragma once

#include "CoreMinimal.h"

namespace LamplighterConvergence
{
	/** Maximum Angels a single night may converge. */
	inline constexpr int32 MaxConvergenceStrength = 6;

	/** Search radius around the player, in blocks. */
	inline constexpr float SpawnRadiusBlocks = 80.0f;

	/** Closest convergence spawn, in blocks. */
	inline constexpr float MinSpawnRadiusBlocks = 36.0f;

	/** Nightly strength: 1 + floor(NightsElapsed / 3), capped at 6. */
	LAMPLIGHTER_API int32 ComputeConvergenceStrength(int32 NightsElapsed);

	/** Stable id carried by convergence Angels so a reload can count them. */
	LAMPLIGHTER_API FName GetConvergenceNestId();
}
