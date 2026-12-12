// LAMPLIGHTER - plain light-source data extracted from a chunk snapshot (VOX-04c).

#pragma once

#include "CoreMinimal.h"
#include "World/VoxelChunkSnapshot.h"

/** One light-emitting block, in world voxel coordinates. */
struct LAMPLIGHTER_API FVoxelLightSource
{
	FIntVector Position = FIntVector::ZeroValue;
	uint8 BlockID = 0;
};

namespace LamplighterLight
{
	/**
	 * Collect torch and electric-lamp positions from an immutable snapshot. Safe on a worker:
	 * reads only the snapshot and writes only OutSources. Positions are world voxel coords so
	 * gameplay queries do not need to add the chunk origin.
	 */
	void ExtractSources(const FVoxelChunkSnapshot& Snapshot, TArray<FVoxelLightSource>& OutSources);
}
