// LAMPLIGHTER - pure rules for the inventory threat tell.

#pragma once

#include "CoreMinimal.h"

namespace LamplighterUI
{
	/** An Angel within this many blocks triggers the inventory threat tell. */
	inline constexpr float ThreatRangeBlocks = 15.0f;

	/** Pulse frequency of the 6 px warm rim (ui-direction.md §3.5). */
	inline constexpr float ThreatPulseHz = 0.8f;

	/** True when the nearest Angel is inside the threat range. */
	inline bool IsThreatInRange(const float DistanceBlocks)
	{
		return DistanceBlocks >= 0.0f && DistanceBlocks < ThreatRangeBlocks;
	}

	/**
	 * Normalized pulse [0, 1] at a world time.
	 *
	 * The rim itself maps this to a 0.08-0.20 alpha so the pulse never becomes a hard flash.
	 */
	inline float ComputeThreatPulse(const double TimeSeconds)
	{
		const double Phase = TimeSeconds * static_cast<double>(ThreatPulseHz) * 2.0 * PI;
		return static_cast<float>(0.5 + 0.5 * FMath::Sin(Phase));
	}
}
