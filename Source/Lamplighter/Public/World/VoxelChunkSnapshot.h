// LAMPLIGHTER - immutable, GC-free voxel chunk snapshot (ADR-0011/0012).

#pragma once

#include "CoreMinimal.h"
#include "VoxelDataTypes.h"

/**
 * Read-only copy of one chunk's authoritative data.
 *
 * It owns only plain arrays and values, so a worker task can consume it without touching an
 * AChunkActor, UWorld or component. A result derived from it records DataRevision; the Game
 * Thread rejects the result when the live chunk has moved past that revision.
 */
struct LAMPLIGHTER_API FVoxelChunkSnapshot
{
	FChunkCoord Coord;
	int32 Height = DEFAULT_CHUNK_SIZE_Z;
	float BlockScale = DEFAULT_BLOCK_SCALE;
	int32 DataRevision = 0;
	bool bIsModified = false;

	/** Flat block array, X + Y*16 + Z*256. */
	TArray<uint8> Blocks;

	/** Highest solid block Z per column, 16*16. */
	TArray<uint8> HeightMap;

	/** Sparse rotation/state, keyed by the same flat index as Blocks. */
	TMap<int32, uint8> Metadata;

	bool IsValid() const
	{
		return Height > 0
			&& Blocks.Num() == CHUNK_SIZE_X * CHUNK_SIZE_Y * Height
			&& HeightMap.Num() == CHUNK_SIZE_X * CHUNK_SIZE_Y;
	}

	FORCEINLINE int32 GetIndex(const int32 X, const int32 Y, const int32 Z) const
	{
		return X + (Y * CHUNK_SIZE_X) + (Z * CHUNK_SIZE_X * CHUNK_SIZE_Y);
	}

	FORCEINLINE bool IsValidCoord(const int32 X, const int32 Y, const int32 Z) const
	{
		return X >= 0 && X < CHUNK_SIZE_X
			&& Y >= 0 && Y < CHUNK_SIZE_Y
			&& Z >= 0 && Z < Height;
	}

	FORCEINLINE uint8 GetBlock(const int32 X, const int32 Y, const int32 Z) const
	{
		if (!IsValidCoord(X, Y, Z))
		{
			return 0;
		}
		const int32 Index = GetIndex(X, Y, Z);
		return Blocks.IsValidIndex(Index) ? Blocks[Index] : 0;
	}

	FORCEINLINE uint8 GetMetadata(const int32 X, const int32 Y, const int32 Z) const
	{
		if (!IsValidCoord(X, Y, Z))
		{
			return 0;
		}
		const uint8* Found = Metadata.Find(GetIndex(X, Y, Z));
		return Found ? *Found : 0;
	}
};
