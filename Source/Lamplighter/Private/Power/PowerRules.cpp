#include "Power/PowerRules.h"

namespace LamplighterPower
{
	bool IsInPowerField(const FIntVector& Lamp, const FIntVector& Generator, const int32 Radius)
	{
		if (Radius < 0)
		{
			return false;
		}
		const int32 Dx = FMath::Abs(Lamp.X - Generator.X);
		const int32 Dy = FMath::Abs(Lamp.Y - Generator.Y);
		const int32 Dz = FMath::Abs(Lamp.Z - Generator.Z);
		return FMath::Max3(Dx, Dy, Dz) <= Radius;
	}

	int32 GetLampLightAt(const FIntVector& Query, const FIntVector& Lamp, const int32 Radius)
	{
		if (Radius <= 0)
		{
			return 0;
		}
		const int32 Distance = FMath::Max3(
			FMath::Abs(Query.X - Lamp.X),
			FMath::Abs(Query.Y - Lamp.Y),
			FMath::Abs(Query.Z - Lamp.Z));
		if (Distance > Radius)
		{
			return 0;
		}
		return FMath::Max(0, LampLightLevel - Distance);
	}

	float TickBatteryCharge(
		const float Charge,
		const float DeltaSeconds,
		const bool bCharging,
		const bool bDischarging,
		const float Capacity,
		const float ChargePerSecond,
		const float DischargePerSecond)
	{
		const float ClampedCapacity = FMath::Max(0.0f, Capacity);
		float Result = FMath::Clamp(Charge, 0.0f, ClampedCapacity);
		const float Step = FMath::Max(0.0f, DeltaSeconds);

		if (bCharging)
		{
			return FMath::Clamp(Result + Step * FMath::Max(0.0f, ChargePerSecond), 0.0f, ClampedCapacity);
		}
		if (bDischarging)
		{
			return FMath::Clamp(Result - Step * FMath::Max(0.0f, DischargePerSecond), 0.0f, ClampedCapacity);
		}
		return Result;
	}

	FGeneratorTickResult TickGenerator(
		const bool bActive,
		const float BurnRemaining,
		const float DeltaSeconds,
		const bool bFuelAvailable,
		const float BurnSeconds)
	{
		FGeneratorTickResult Result;
		Result.BurnRemaining = FMath::Max(0.0f, BurnRemaining);
		const float Step = FMath::Max(0.0f, DeltaSeconds);

		if (!bActive)
		{
			if (bFuelAvailable)
			{
				Result.bActive = true;
				Result.BurnRemaining = FMath::Max(0.0f, BurnSeconds);
				Result.bConsumeFuel = true;
			}
			return Result;
		}

		Result.BurnRemaining -= Step;
		if (Result.BurnRemaining > 0.0f)
		{
			Result.bActive = true;
			return Result;
		}

		if (bFuelAvailable)
		{
			Result.bActive = true;
			Result.BurnRemaining = FMath::Max(0.0f, BurnSeconds);
			Result.bConsumeFuel = true;
		}
		else
		{
			Result.bActive = false;
			Result.BurnRemaining = 0.0f;
		}
		return Result;
	}
}
