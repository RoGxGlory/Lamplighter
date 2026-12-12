#pragma once

#include "CoreMinimal.h"
#include "VoxelDataTypes.h"
#include "VoxelNoise.h"

/**
 * Immutable, plain-data inputs for one terrain-generation pass.
 *
 * Captured on the Game Thread and copied into a worker. It contains no UObject references, and
 * FVoxelNoise only exposes const sampling functions, so concurrent copies are safe to read.
 */
struct LAMPLIGHTER_API FVoxelTerrainSettings
{
	FVoxelNoise Noise;
	int32 WorldSeed = 1337;
	int32 ChunkHeight = DEFAULT_CHUNK_SIZE_Z;
	float BiomeBlendWarp = 3.0f;
	float BiomeBlendNoise = 0.010f;
	float BiomeHeightRamp = 0.06f;
	bool bEnableCaves = true;
	bool bEnableOres = true;
};

/**
 * Plain per-chunk terrain output produced off the Game Thread.
 *
 * Blocks use the same index layout as AChunkActor:
 *     X + Y * CHUNK_SIZE_X + Z * CHUNK_SIZE_X * CHUNK_SIZE_Y
 * Column arrays are indexed X + Y * CHUNK_SIZE_X.
 */
struct LAMPLIGHTER_API FVoxelTerrainResult
{
	TArray<uint8> Blocks;
	TArray<uint8> ColumnBiomes;
	TArray<int32> ColumnHeights;
	int32 Height = DEFAULT_CHUNK_SIZE_Z;

	/** True when the block buffer and both column arrays have the expected sizes. */
	bool IsValid() const;

	int32 NumBlocks() const;
};

namespace LamplighterTerrain
{
	/** Shared biome-field sampling used by both the Game Thread queries and the worker pass. */
	void SampleBiomeFields(
		const FVoxelTerrainSettings& Settings,
		int32 WorldX,
		int32 WorldY,
		float& OutContinental,
		float& OutTemp,
		float& OutMoisture);

	float GetBiomeBlendBand(const FVoxelTerrainSettings& Settings, int32 WorldX, int32 WorldY);

	EBiomeType ClassifyBiomeFields(float Continental, float Temp, float Moisture);

	float DesertBlendFromFields(
		const FVoxelTerrainSettings& Settings,
		int32 WorldX,
		int32 WorldY,
		float Temp,
		float Moisture);

	int32 GetTerrainHeight(
		const FVoxelTerrainSettings& Settings,
		int32 WorldX,
		int32 WorldY,
		EBiomeType Biome,
		float DesertBlend = -1.0f);

	/**
	 * Deterministic terrain/cave/ore pass. Safe on any thread: reads only Settings and writes
	 * only OutResult. Trees, villages, POIs and saved deltas are intentionally not applied here;
	 * they stay in the Game Thread publication step.
	 */
	void GenerateChunk(
		const FVoxelTerrainSettings& Settings,
		const FChunkCoord& Coord,
		FVoxelTerrainResult& OutResult);
}
