// LAMPLIGHTER - pure snapshot mesher (VOX-03b).
//
// The mesher consumes only FVoxelChunkSnapshot: no AChunkActor, UWorld, component or
// WorldGenerator is dereferenced. The original AChunkActor mesher remains the default until
// mdw.Voxel.SnapshotMesher is enabled and parity is proven.

#pragma once

#include "CoreMinimal.h"
#include "ChunkActor.h"
#include "World/VoxelChunkSnapshot.h"

class LAMPLIGHTER_API FVoxelMesher
{
public:
	/** Build both mesh sections from an immutable snapshot. Safe on a worker thread. */
	static void Generate(
		const FVoxelChunkSnapshot& Snapshot,
		FChunkMeshData& OutSolidMeshData,
		FChunkMeshData& OutNonSolidMeshData);

private:
	explicit FVoxelMesher(const FVoxelChunkSnapshot& InSnapshot);

	/** Local flat-index view; only in-chunk indices are requested by the mesher. */
	struct FBlockArray
	{
		const FVoxelChunkSnapshot* Snapshot = nullptr;
		uint8 operator[](int32 Index) const;
	};

	struct FMeta
	{
		const FVoxelChunkSnapshot* Snapshot = nullptr;
		const uint8* Find(int32 Index) const;
	};

	/** Drop-in view of the WorldGenerator surface used by the legacy mesher. */
	struct FWorld
	{
		const FVoxelChunkSnapshot* Snapshot = nullptr;

		bool IsValid() const { return Snapshot && Snapshot->bHasWorldTables; }
		const FWorld* operator->() const { return this; }

		int32 GetTextureForBlock(uint8 BlockID, EBlockFace Face) const;
		bool IsBlockTransparent(uint8 BlockID) const;
		bool IsTopFaceIsotropic(uint8 BlockID) const;
		bool GetVoxelAt(int32 WorldX, int32 WorldY, int32 WorldZ, uint8& OutBlockID) const;
		void GetSurfaceMaterialWeightGrid(
			int32 BaseX,
			int32 BaseY,
			int32 SizeX,
			int32 SizeY,
			TArray<float>& OutGrass,
			TArray<float>& OutSand,
			TArray<float>& OutStone) const;
	};

	int32 GetBlockIndex(int32 X, int32 Y, int32 Z) const;
	uint8 GetBlock(int32 X, int32 Y, int32 Z) const;

	bool ShouldRenderFace(uint8 CurrentBlockID, int32 NeighborX, int32 NeighborY, int32 NeighborZ) const;

	void AddFace(
		FChunkMeshData& MeshData,
		const FVector& BlockPos,
		EBlockFace Face,
		uint8 BlockID,
		int32 TextureIndex,
		int32 SecondaryTextureIndex,
		const FVector4& CornerBlendWeights) const;

	void AddTorchMesh(
		FChunkMeshData& MeshData,
		const FVector& BlockPos,
		int32 TextureIndex) const;

	void GenerateMeshData(
		FChunkMeshData& OutSolidMeshData,
		FChunkMeshData& OutNonSolidMeshData) const;

	const FVoxelChunkSnapshot& Snapshot;
	FChunkCoord ChunkCoord;
	int32 ChunkHeight = DEFAULT_CHUNK_SIZE_Z;
	float BlockScale = DEFAULT_BLOCK_SCALE;
	bool bEnableTopTextureBlending = false;
	bool bStochasticTopUVs = false;

	FBlockArray BlockData;
	FMeta BlockMetadata;
	FWorld WorldGenerator;
};
