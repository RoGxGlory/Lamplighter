// LAMPLIGHTER - deterministic POI layout construction.

#pragma once

#include "CoreMinimal.h"
#include "World/POITypes.h"
#include "VoxelDataTypes.h"

namespace LamplighterPOI
{
	/**
	 * Build the deterministic layout for one region.
	 *
	 * Pure: it only reads the seed and the two samplers. HeightSampler returns the terrain
	 * surface Z at a world (X, Y); BiomeSampler returns the biome. The result is empty when the
	 * region has no POI or a placement constraint fails.
	 *
	 * bForceChapel is an authoring/debug switch; it bypasses the biome weight roll but still
	 * applies the terrain constraints.
	 */
	LAMPLIGHTER_API FPOILayout BuildLayout(
		const FIntPoint& RegionCoord,
		int32 WorldSeed,
		int32 ChunkHeight,
		TFunctionRef<int32(int32, int32)> HeightSampler,
		TFunctionRef<EBiomeType(int32, int32)> BiomeSampler,
		bool bForceChapel = false);

	/** Region coordinate that owns a world column. RegionSize is divisible by the chunk size. */
	LAMPLIGHTER_API FIntPoint RegionForWorldColumn(int32 WorldX, int32 WorldY);

	/** Deterministic candidate column for a region (before biome/constraint checks). */
	LAMPLIGHTER_API void ComputeCandidate(
		const FIntPoint& RegionCoord,
		int32 WorldSeed,
		int32& OutWorldX,
		int32& OutWorldY);

	/** Authored container at a world voxel, or null. */
	LAMPLIGHTER_API const FPOIContainerSpec* FindContainerAtVoxel(
		const FPOILayout& Layout,
		const FIntVector& Voxel);

	/** Stable POI/nest id for a region. */
	LAMPLIGHTER_API FName MakeNestId(const FIntPoint& RegionCoord);
}
