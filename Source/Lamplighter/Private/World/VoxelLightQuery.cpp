#include "World/VoxelLightQuery.h"

#include "DayNightCycleSystem.h"
#include "VoxelDataTypes.h"
#include "WorldGenerator.h"

namespace VoxelLightQuery
{
	bool IsExposedToSky(const AWorldGenerator* WorldGenerator, const FIntVector& Voxel)
	{
		if (!WorldGenerator)
		{
			return true;
		}

		for (int32 Z = Voxel.Z + 1; Z < WorldGenerator->ChunkHeight; ++Z)
		{
			uint8 BlockID = 0;
			if (WorldGenerator->GetVoxelAt(Voxel.X, Voxel.Y, Z, BlockID)
				&& BlockID != 0
				&& !FBlockHelpers::IsNonSolidBlock(BlockID))
			{
				return false;
			}
		}
		return true;
	}

	bool HasNearbyTorch(
		const AWorldGenerator* WorldGenerator,
		const FIntVector& Voxel,
		const int32 RadiusBlocks)
	{
		if (!WorldGenerator || RadiusBlocks <= 0)
		{
			return false;
		}

		const int32 Radius = RadiusBlocks;
		const int32 RadiusSquared = Radius * Radius;
		for (int32 Dx = -Radius; Dx <= Radius; ++Dx)
		{
			for (int32 Dy = -Radius; Dy <= Radius; ++Dy)
			{
				for (int32 Dz = -Radius; Dz <= Radius; ++Dz)
				{
					if (Dx * Dx + Dy * Dy + Dz * Dz > RadiusSquared)
					{
						continue;
					}

					uint8 BlockID = 0;
					if (WorldGenerator->GetVoxelAt(Voxel.X + Dx, Voxel.Y + Dy, Voxel.Z + Dz, BlockID)
						&& BlockID == static_cast<uint8>(EBlockType::Torch))
					{
						return true;
					}
				}
			}
		}
		return false;
	}

	int32 CalculateLightLevel(
		const AWorldGenerator* WorldGenerator,
		const UDayNightCycleSystem* DayNight,
		const FIntVector& Voxel,
		const int32 TorchRadius)
	{
		if (!WorldGenerator)
		{
			return 15;
		}

		int32 LightLevel = 0;
		if (IsExposedToSky(WorldGenerator, Voxel))
		{
			LightLevel = (DayNight && !DayNight->IsDay()) ? 4 : 15;
		}

		if (HasNearbyTorch(WorldGenerator, Voxel, TorchRadius))
		{
			LightLevel = FMath::Max(LightLevel, 14);
		}

		// Powered lamps are a gameplay light source even when the 16-light render pool is full.
		LightLevel = FMath::Max(LightLevel, WorldGenerator->GetPowerLightAt(Voxel));
		return LightLevel;
	}
}
