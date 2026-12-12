#include "Power/PowerRules.h"

#include "Containers/Queue.h"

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

	int32 FloodPoweredCables(
		const TSet<FIntVector>& Cables,
		const TArray<FIntVector>& Sources,
		TSet<FIntVector>& OutPoweredCables)
	{
		OutPoweredCables.Reset();
		if (Cables.Num() == 0)
		{
			return 0;
		}

		static const FIntVector Directions[6] = {
			FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
			FIntVector(0, 1, 0), FIntVector(0, -1, 0),
			FIntVector(0, 0, 1), FIntVector(0, 0, -1),
		};

		TQueue<FIntVector> Queue;
		auto EnqueueCableNeighbors = [&](const FIntVector& Position)
		{
			for (const FIntVector& Direction : Directions)
			{
				const FIntVector Neighbor = Position + Direction;
				if (Cables.Contains(Neighbor) && !OutPoweredCables.Contains(Neighbor))
				{
					OutPoweredCables.Add(Neighbor);
					Queue.Enqueue(Neighbor);
				}
			}
		};

		for (const FIntVector& Source : Sources)
		{
			EnqueueCableNeighbors(Source);
		}

		FIntVector Position;
		while (Queue.Dequeue(Position))
		{
			EnqueueCableNeighbors(Position);
		}
		return OutPoweredCables.Num();
	}

	int32 AllocateLampSupply(
		const int32 LampCount,
		const float SupplyEUPerSecond,
		const float DrawPerLampEUPerSecond)
	{
		if (LampCount <= 0 || SupplyEUPerSecond <= 0.0f || DrawPerLampEUPerSecond <= 0.0f)
		{
			return 0;
		}

		// The epsilon keeps an exact budget (5 EU/s / 1 EU per lamp) from flooring to 4.
		const int32 MaxBySupply = FMath::FloorToInt(
			SupplyEUPerSecond / DrawPerLampEUPerSecond + KINDA_SMALL_NUMBER);
		return FMath::Clamp(MaxBySupply, 0, LampCount);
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
