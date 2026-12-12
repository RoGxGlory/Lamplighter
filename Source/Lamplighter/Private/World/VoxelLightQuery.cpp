#include "World/VoxelLightQuery.h"

#include "DayNightCycleSystem.h"
#include "VoxelDataTypes.h"
#include "WorldGenerator.h"

namespace VoxelLightQuery
{
	bool IsExposedToSky(const AWorldGenerator* WorldGenerator, const FIntVector& Voxel)
	{
		return WorldGenerator ? WorldGenerator->IsVoxelSkyExposed(Voxel) : true;
	}

	bool HasNearbyTorch(
		const AWorldGenerator* WorldGenerator,
		const FIntVector& Voxel,
		const int32 RadiusBlocks)
	{
		return WorldGenerator ? WorldGenerator->HasNearbyTorch(Voxel, RadiusBlocks) : false;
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
