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

	// ---- mesh-only inputs (filled by AChunkActor::BuildMeshSnapshot) -----------------

	/** 18 x 18 x Height with a one-block X/Y border; index (X+1)+(Y+1)*18+Z*324. */
	TArray<uint8> PaddedBlocks;

	/** True when the source chunk had a valid WorldGenerator for lookup tables. */
	bool bHasWorldTables = false;

	/** bEnableTopTextureBlending && bHasWorldTables. */
	bool bEnableSurfaceBlending = false;

	bool bStochasticTopUVs = false;

	/** 17 x 17 biome surface weights, valid when bEnableSurfaceBlending. */
	TArray<float> GrassWeights;
	TArray<float> SandWeights;
	TArray<float> StoneWeights;

	/** 256 * 6 texture slices (BlockID * 6 + Face). */
	TArray<int32> FaceTextures;

	/** 256 transparency flags. */
	TArray<uint8> TransparentBlocks;

	/** 256 top-face isotropy flags. */
	TArray<uint8> IsotropicBlocks;

	static constexpr int32 PaddedWidth = CHUNK_SIZE_X + 2;

	FORCEINLINE int32 GetPaddedIndex(const int32 X, const int32 Y, const int32 Z) const
	{
		return (X + 1) + (Y + 1) * PaddedWidth + Z * PaddedWidth * PaddedWidth;
	}

	FORCEINLINE uint8 GetPaddedBlock(const int32 X, const int32 Y, const int32 Z) const
	{
		if (X < -1 || X > CHUNK_SIZE_X || Y < -1 || Y > CHUNK_SIZE_Y || Z < 0 || Z >= Height)
		{
			return 0;
		}
		const int32 Index = GetPaddedIndex(X, Y, Z);
		return PaddedBlocks.IsValidIndex(Index) ? PaddedBlocks[Index] : 0;
	}

	FORCEINLINE int32 GetTexture(const uint8 BlockID, const EBlockFace Face) const
	{
		const int32 Index = static_cast<int32>(BlockID) * 6 + static_cast<int32>(Face);
		return FaceTextures.IsValidIndex(Index) ? FaceTextures[Index] : 0;
	}

	FORCEINLINE bool IsTransparent(const uint8 BlockID) const
	{
		return TransparentBlocks.IsValidIndex(BlockID) && TransparentBlocks[BlockID] != 0;
	}

	FORCEINLINE bool IsIsotropic(const uint8 BlockID) const
	{
		return IsotropicBlocks.IsValidIndex(BlockID) && IsotropicBlocks[BlockID] != 0;
	}

	/** World-space voxel lookup for the one-block X/Y border used by meshing. */
	FORCEINLINE bool GetWorldVoxel(
		const int32 WorldX,
		const int32 WorldY,
		const int32 Z,
		uint8& OutBlock) const
	{
		if (Z < 0 || Z >= Height)
		{
			OutBlock = 0;
			return false;
		}
		const int32 LocalX = WorldX - Coord.X * CHUNK_SIZE_X;
		const int32 LocalY = WorldY - Coord.Y * CHUNK_SIZE_Y;
		if (LocalX < -1 || LocalX > CHUNK_SIZE_X || LocalY < -1 || LocalY > CHUNK_SIZE_Y)
		{
			OutBlock = 0;
			return false;
		}
		OutBlock = GetPaddedBlock(LocalX, LocalY, Z);
		return true;
	}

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
