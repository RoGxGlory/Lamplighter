// LAMPLIGHTER - pure power-field and generator fuel rules.

#pragma once

#include "CoreMinimal.h"

/** Result of one generator tick. Pure data, used by the world and by tests. */
struct LAMPLIGHTER_API FGeneratorTickResult
{
	bool bActive = false;
	float BurnRemaining = 0.0f;
	bool bConsumeFuel = false;
};

namespace LamplighterPower
{
	/** Electric lamp light level at its own voxel (full daylight equivalent). */
	constexpr int32 LampLightLevel = 15;

	/** Lamp light radius in blocks (safe through level 7 at the edge). */
	constexpr int32 LampLightRadius = 8;

	/** A lamp must be within this Chebyshev radius of an active generator. */
	constexpr int32 PowerFieldRadius = 8;

	/** A charged battery powers lamps within this Chebyshev radius. */
	constexpr int32 BatteryPowerRadius = 8;

	/** Full battery capacity, in seconds of one-lamp draw. */
	constexpr float BatteryCapacitySeconds = 600.0f;

	/** Charging speed while the generator field reaches the battery. */
	constexpr float BatteryChargePerSecond = 5.0f;

	/** Discharge speed while the battery powers at least one lamp. */
	constexpr float BatteryDischargePerSecond = 1.0f;

	/**
	 * Advance a battery charge in [0, Capacity]. Charging wins over discharging; the result is
	 * a pure value so the economy can be tested without a world.
	 */
	/**
	 * Flood the cable blocks reachable from any source through six-neighbour cable steps.
	 * OutPoweredCables receives the connected cables; the return value is their count.
	 */
	LAMPLIGHTER_API int32 FloodPoweredCables(
		const TSet<FIntVector>& Cables,
		const TArray<FIntVector>& Sources,
		TSet<FIntVector>& OutPoweredCables);

	LAMPLIGHTER_API float TickBatteryCharge(
		float Charge,
		float DeltaSeconds,
		bool bCharging,
		bool bDischarging,
		float Capacity = BatteryCapacitySeconds,
		float ChargePerSecond = BatteryChargePerSecond,
		float DischargePerSecond = BatteryDischargePerSecond);

	/** One coal block burns for this long. */
	constexpr float CoalBurnSeconds = 80.0f;

	/** Chebyshev (cube) distance test used by the v1 local power field. */
	LAMPLIGHTER_API bool IsInPowerField(
		const FIntVector& Lamp,
		const FIntVector& Generator,
		int32 Radius = PowerFieldRadius);

	/** Lamp contribution at a query voxel; 0 outside the radius. */
	LAMPLIGHTER_API int32 GetLampLightAt(
		const FIntVector& Query,
		const FIntVector& Lamp,
		int32 Radius = LampLightRadius);

	/**
	 * Advance one generator.
	 *
	 * Fuel is consumed only when the burn timer reaches zero (or when an idle generator is
	 * started). The result is a pure function so automation tests can cover the burn/refuel
	 * transitions without a world.
	 */
	LAMPLIGHTER_API FGeneratorTickResult TickGenerator(
		bool bActive,
		float BurnRemaining,
		float DeltaSeconds,
		bool bFuelAvailable,
		float BurnSeconds = CoalBurnSeconds);
}
