// LAMPLIGHTER - pure HUD rules shared by the overlay widgets and automation tests.

#pragma once

#include "CoreMinimal.h"

namespace LamplighterUI
{
	/**
	 * Blood-on-screen strength for a health fraction.
	 *
	 * Full health is a clean screen; the first specks appear around 70%, then the overlay
	 * ramps to a heavy arterial wash as health approaches zero. Death keeps the blood but the
	 * death panel sits above it.
	 */
	FORCEINLINE float ComputeBloodOverlayOpacity(const float HealthPercent, const bool bDead)
	{
		if (bDead)
		{
			return 0.86f;
		}

		const float Health = FMath::Clamp(HealthPercent, 0.0f, 1.0f);
		if (Health >= 0.70f)
		{
			return 0.0f;
		}

		const float Alpha = FMath::Lerp(0.82f, 0.0f, Health / 0.70f);
		return FMath::Clamp(Alpha, 0.0f, 0.82f);
	}

	/** Target volume for the out-of-breath loop; silent above 25% stamina. */
	FORCEINLINE float ComputeLowStaminaBreathVolume(const float StaminaPercent)
	{
		const float Stamina = FMath::Clamp(StaminaPercent, 0.0f, 1.0f);
		if (Stamina >= 0.25f)
		{
			return 0.0f;
		}

		return FMath::Clamp(FMath::Lerp(0.55f, 0.0f, Stamina / 0.25f), 0.0f, 0.55f);
	}
}
