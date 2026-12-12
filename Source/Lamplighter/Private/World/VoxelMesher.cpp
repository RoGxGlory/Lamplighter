#include "World/VoxelMesher.h"

uint8 FVoxelMesher::FBlockArray::operator[](const int32 Index) const
{
	if (!Snapshot)
	{
		return 0;
	}
	const int32 X = Index % CHUNK_SIZE_X;
	const int32 Y = (Index / CHUNK_SIZE_X) % CHUNK_SIZE_Y;
	const int32 Z = Index / (CHUNK_SIZE_X * CHUNK_SIZE_Y);
	return Snapshot->GetBlock(X, Y, Z);
}

const uint8* FVoxelMesher::FMeta::Find(const int32 Index) const
{
	return Snapshot ? Snapshot->Metadata.Find(Index) : nullptr;
}

int32 FVoxelMesher::FWorld::GetTextureForBlock(const uint8 BlockID, const EBlockFace Face) const
{
	return Snapshot ? Snapshot->GetTexture(BlockID, Face) : 0;
}

bool FVoxelMesher::FWorld::IsBlockTransparent(const uint8 BlockID) const
{
	return Snapshot && Snapshot->IsTransparent(BlockID);
}

bool FVoxelMesher::FWorld::IsTopFaceIsotropic(const uint8 BlockID) const
{
	return Snapshot && Snapshot->IsIsotropic(BlockID);
}

bool FVoxelMesher::FWorld::GetVoxelAt(
	const int32 WorldX,
	const int32 WorldY,
	const int32 WorldZ,
	uint8& OutBlockID) const
{
	if (!Snapshot)
	{
		OutBlockID = 0;
		return false;
	}
	return Snapshot->GetWorldVoxel(WorldX, WorldY, WorldZ, OutBlockID);
}

void FVoxelMesher::FWorld::GetSurfaceMaterialWeightGrid(
	int32,
	int32,
	int32,
	int32,
	TArray<float>& OutGrass,
	TArray<float>& OutSand,
	TArray<float>& OutStone) const
{
	constexpr int32 GridCount = (CHUNK_SIZE_X + 1) * (CHUNK_SIZE_Y + 1);
	if (!Snapshot || Snapshot->GrassWeights.Num() != GridCount)
	{
		OutGrass.Init(0.0f, GridCount);
		OutSand.Init(0.0f, GridCount);
		OutStone.Init(0.0f, GridCount);
		return;
	}
	OutGrass = Snapshot->GrassWeights;
	OutSand = Snapshot->SandWeights;
	OutStone = Snapshot->StoneWeights;
}

FVoxelMesher::FVoxelMesher(const FVoxelChunkSnapshot& InSnapshot)
	: Snapshot(InSnapshot)
	, ChunkCoord(InSnapshot.Coord)
	, ChunkHeight(InSnapshot.Height)
	, BlockScale(InSnapshot.BlockScale)
	, bEnableTopTextureBlending(InSnapshot.bEnableSurfaceBlending)
	, bStochasticTopUVs(InSnapshot.bStochasticTopUVs)
{
	BlockData.Snapshot = &InSnapshot;
	BlockMetadata.Snapshot = &InSnapshot;
	WorldGenerator.Snapshot = &InSnapshot;
}

void FVoxelMesher::Generate(
	const FVoxelChunkSnapshot& Snapshot,
	FChunkMeshData& OutSolidMeshData,
	FChunkMeshData& OutNonSolidMeshData)
{
	FVoxelMesher Mesher(Snapshot);
	Mesher.GenerateMeshData(OutSolidMeshData, OutNonSolidMeshData);
}

int32 FVoxelMesher::GetBlockIndex(const int32 X, const int32 Y, const int32 Z) const
{
	return X + (Y * CHUNK_SIZE_X) + (Z * CHUNK_SIZE_X * CHUNK_SIZE_Y);
}

uint8 FVoxelMesher::GetBlock(const int32 X, const int32 Y, const int32 Z) const
{
	return Snapshot.GetBlock(X, Y, Z);
}

bool FVoxelMesher::ShouldRenderFace(uint8 CurrentBlockID, int32 NeighborX, int32 NeighborY, int32 NeighborZ) const
{
	// Vertical boundary checks
	if (NeighborZ < 0)
	{
		return true; // Bedrock bottom floor face seals the world from below
	}
	if (NeighborZ >= ChunkHeight)
	{
		return true; // Sky is air, render top face
	}

	// Inside this chunk
	if (NeighborX >= 0 && NeighborX < CHUNK_SIZE_X &&
	    NeighborY >= 0 && NeighborY < CHUNK_SIZE_Y)
	{
		uint8 NeighborBlock = GetBlock(NeighborX, NeighborY, NeighborZ);
		if (NeighborBlock == 0)
		{
			return true; // Air
		}

		// Cull interior face between touching glass blocks (Minecraft-style)
		if (CurrentBlockID == static_cast<uint8>(EBlockType::Glass) && NeighborBlock == static_cast<uint8>(EBlockType::Glass))
		{
			return false;
		}

		if (WorldGenerator.IsValid())
		{
			return WorldGenerator->IsBlockTransparent(NeighborBlock);
		}
		return false;
	}

	// Cross-chunk boundary query
	if (WorldGenerator.IsValid())
	{
		int32 WorldVoxelX = (ChunkCoord.X * CHUNK_SIZE_X) + NeighborX;
		int32 WorldVoxelY = (ChunkCoord.Y * CHUNK_SIZE_Y) + NeighborY;
		uint8 NeighborBlock = 0;
		if (WorldGenerator->GetVoxelAt(WorldVoxelX, WorldVoxelY, NeighborZ, NeighborBlock))
		{
			if (NeighborBlock == 0)
			{
				return true;
			}

			// Cull interior face between touching glass blocks across chunks
			if (CurrentBlockID == static_cast<uint8>(EBlockType::Glass) && NeighborBlock == static_cast<uint8>(EBlockType::Glass))
			{
				return false;
			}

			return WorldGenerator->IsBlockTransparent(NeighborBlock);
		}

		// Neighbor chunk not yet loaded: render edge faces so cross-section profile is solid!
		return true;
	}

	return true;
}

void FVoxelMesher::AddFace(
	FChunkMeshData& MeshData,
	const FVector& BlockPos,
	EBlockFace Face,
	uint8 BlockID,
	int32 TextureIndex,
	int32 SecondaryTextureIndex,
	const FVector4& CornerBlendWeights
) const
{
	const int32 StartIndex = MeshData.Vertices.Num();
	const float S = BlockScale;
	const int32 SecondarySlice = (SecondaryTextureIndex >= 0) ? SecondaryTextureIndex : TextureIndex;

	FVector V0, V1, V2, V3;
	FVector Normal;

	switch (Face)
	{
	case EBlockFace::Top: // +Z
		Normal = FVector(0.0f, 0.0f, 1.0f);
		V0 = BlockPos + FVector(0.0f, 0.0f, S);
		V1 = BlockPos + FVector(S, 0.0f, S);
		V2 = BlockPos + FVector(S, S, S);
		V3 = BlockPos + FVector(0.0f, S, S);
		break;

	case EBlockFace::Bottom: // -Z
		Normal = FVector(0.0f, 0.0f, -1.0f);
		V0 = BlockPos + FVector(0.0f, S, 0.0f);
		V1 = BlockPos + FVector(S, S, 0.0f);
		V2 = BlockPos + FVector(S, 0.0f, 0.0f);
		V3 = BlockPos + FVector(0.0f, 0.0f, 0.0f);
		break;

	case EBlockFace::North: // +X
		Normal = FVector(1.0f, 0.0f, 0.0f);
		V0 = BlockPos + FVector(S, 0.0f, 0.0f);
		V1 = BlockPos + FVector(S, S, 0.0f);
		V2 = BlockPos + FVector(S, S, S);
		V3 = BlockPos + FVector(S, 0.0f, S);
		break;

	case EBlockFace::South: // -X
		Normal = FVector(-1.0f, 0.0f, 0.0f);
		V0 = BlockPos + FVector(0.0f, S, 0.0f);
		V1 = BlockPos + FVector(0.0f, 0.0f, 0.0f);
		V2 = BlockPos + FVector(0.0f, 0.0f, S);
		V3 = BlockPos + FVector(0.0f, S, S);
		break;

	case EBlockFace::East: // +Y
		Normal = FVector(0.0f, 1.0f, 0.0f);
		V0 = BlockPos + FVector(S, S, 0.0f);
		V1 = BlockPos + FVector(0.0f, S, 0.0f);
		V2 = BlockPos + FVector(0.0f, S, S);
		V3 = BlockPos + FVector(S, S, S);
		break;

	case EBlockFace::West: // -Y
		Normal = FVector(0.0f, -1.0f, 0.0f);
		V0 = BlockPos + FVector(0.0f, 0.0f, 0.0f);
		V1 = BlockPos + FVector(S, 0.0f, 0.0f);
		V2 = BlockPos + FVector(S, 0.0f, S);
		V3 = BlockPos + FVector(0.0f, 0.0f, S);
		break;
	}

	MeshData.Vertices.Add(V0);
	MeshData.Vertices.Add(V1);
	MeshData.Vertices.Add(V2);
	MeshData.Vertices.Add(V3);

	// Triangles (two CCW triangles forming a quad facing outwards)
	// UE5 ProceduralMeshComponent uses CCW winding for front-facing triangles
	MeshData.Triangles.Add(StartIndex + 0);
	MeshData.Triangles.Add(StartIndex + 2);
	MeshData.Triangles.Add(StartIndex + 1);

	MeshData.Triangles.Add(StartIndex + 0);
	MeshData.Triangles.Add(StartIndex + 3);
	MeshData.Triangles.Add(StartIndex + 2);

	// Normals
	MeshData.Normals.Add(Normal);
	MeshData.Normals.Add(Normal);
	MeshData.Normals.Add(Normal);
	MeshData.Normals.Add(Normal);

	// Determine if this texture is isotropic (seamlessly rotatable by 90-degree steps without directional misalignment).
	// Keyed on the block ID: the texture slice indices are driven by Block_DataTable and change independently.
	const bool bIsIsotropic = WorldGenerator.IsValid() && WorldGenerator->IsTopFaceIsotropic(BlockID);

	int32 Rot = 0;
	uint32 PosHash = 0;
	if (bIsIsotropic && (Face == EBlockFace::Top || Face == EBlockFace::Bottom))
	{
		const int32 LocalX = FMath::RoundToInt(BlockPos.X / S);
		const int32 LocalY = FMath::RoundToInt(BlockPos.Y / S);
		const int32 LocalZ = FMath::RoundToInt(BlockPos.Z / S);
		const int32 WorldX = ChunkCoord.X * CHUNK_SIZE_X + LocalX;
		const int32 WorldY = ChunkCoord.Y * CHUNK_SIZE_Y + LocalY;
		const int32 WorldZ = LocalZ;

		// Deterministic 2-bit rotation from spatial integer coordinates
		PosHash = (static_cast<uint32>(WorldX) * 73856093u) ^
		          (static_cast<uint32>(WorldY) * 19349663u) ^
		          (static_cast<uint32>(WorldZ) * 83492791u);
		Rot = PosHash & 3;
	}

	// Tangents aligned with rotated U direction for accurate normal mapping
	static const FVector TopTangents[4] = {
		FVector(1.0f, 0.0f, 0.0f),
		FVector(0.0f, 1.0f, 0.0f),
		FVector(-1.0f, 0.0f, 0.0f),
		FVector(0.0f, -1.0f, 0.0f)
	};

	static const FVector BottomTangents[4] = {
		FVector(1.0f, 0.0f, 0.0f),
		FVector(0.0f, -1.0f, 0.0f),
		FVector(-1.0f, 0.0f, 0.0f),
		FVector(0.0f, 1.0f, 0.0f)
	};

	FVector TangentDir;
	if (Face == EBlockFace::Top)
	{
		TangentDir = TopTangents[Rot];
	}
	else if (Face == EBlockFace::Bottom)
	{
		TangentDir = BottomTangents[Rot];
	}
	else
	{
		TangentDir = FVector::CrossProduct(Normal, FVector::UpVector);
	}

	const FProcMeshTangent Tangent(TangentDir.GetSafeNormal(), false);
	MeshData.Tangents.Add(Tangent);
	MeshData.Tangents.Add(Tangent);
	MeshData.Tangents.Add(Tangent);
	MeshData.Tangents.Add(Tangent);

	// UV0 mapping:
	// For Top/Bottom faces of isotropic blocks, rotate UVs by 0, 90, 180, or 270 degrees to break tiling patterns.
	// For vertical side faces: V0/V1 are bottom (Z=0, UV V=1.0), V2/V3 are top (Z=S, UV V=0.0).
	// This ensures upright textures so the grass fringe is at the TOP of the block, connecting to grass top.
	static const FVector2D RotatedUVs[4][4] = {
		{ FVector2D(0.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(1.0f, 1.0f), FVector2D(0.0f, 1.0f) }, // Rot 0
		{ FVector2D(0.0f, 1.0f), FVector2D(0.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(1.0f, 1.0f) }, // Rot 1 (90 deg CW)
		{ FVector2D(1.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(0.0f, 0.0f), FVector2D(1.0f, 0.0f) }, // Rot 2 (180 deg CW)
		{ FVector2D(1.0f, 0.0f), FVector2D(1.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(0.0f, 0.0f) }  // Rot 3 (270 deg CW)
	};

	if (Face == EBlockFace::Top || Face == EBlockFace::Bottom)
	{
		// Stochastic phase shift (isotropic textures only): neighbouring blocks sample a
		// differently aligned window of the same seamless tile, which removes the visible
		// "chessboard" repetition of the voxel grid.
		// NOTE: the offset is intentionally NOT wrapped with Frac - that would collapse all
		// four corners onto the same UV and the face would sample a single texel. The texture
		// array sampler is set to Wrap, so values outside [0,1] tile correctly.
		// The offset is quantised to 1/32 of a tile so it lands on whole texels for the
		// 16/32/64 px block textures (and keeps nearest-neighbour sampling crisp).
		FVector2D Jitter(0.0f, 0.0f);
		if (bStochasticTopUVs && bIsIsotropic)
		{
			Jitter.X = static_cast<float>((PosHash >> 2) & 31u) / 32.0f;
			Jitter.Y = static_cast<float>((PosHash >> 7) & 31u) / 32.0f;
		}

		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector2D UV = RotatedUVs[Rot][Index] + Jitter;
			MeshData.UV0.Add(UV);
		}
	}
	else
	{
		MeshData.UV0.Add(FVector2D(0.0f, 1.0f));
		MeshData.UV0.Add(FVector2D(1.0f, 1.0f));
		MeshData.UV0.Add(FVector2D(1.0f, 0.0f));
		MeshData.UV0.Add(FVector2D(0.0f, 0.0f));
	}

	// Foliage wind flag (vertex color G): M_Global's WorldPositionOffset only moves
	// vertices whose G is 1, so leaves sway and every other block stays put.
	// G used to carry the world-space tiling-breakup mask, but no material node ever
	// sampled it (the breakup moved to the stochastic UV jitter below), so the channel
	// was free. Torches, item pickups and destruction particles all write G = 0.
	const float WindWeight = (BlockID == static_cast<uint8>(EBlockType::Leaves)) ? 1.0f : 0.0f;

	// UV1.X stores the primary Texture2DArray slice index.
	// UV1.Y stores the secondary (biome neighbour) slice index used for cross-fading tops.
	const float TexSlice = static_cast<float>(TextureIndex);
	const float SecondaryTexSlice = static_cast<float>(SecondarySlice);
	MeshData.UV1.Add(FVector2D(TexSlice, SecondaryTexSlice));
	MeshData.UV1.Add(FVector2D(TexSlice, SecondaryTexSlice));
	MeshData.UV1.Add(FVector2D(TexSlice, SecondaryTexSlice));
	MeshData.UV1.Add(FVector2D(TexSlice, SecondaryTexSlice));

	// R = slice index, G = foliage wind flag, B = biome blend weight, A = ambient occlusion
	// Top faces receive per-corner weights so the cross-fade interpolates across the quad
	// instead of banding at block boundaries.
	// The mesh sections are created with bSRGBConversion=true so the material's VertexColor
	// node decodes this channel back to the same linear value. With the default (false) the
	// 8-bit storage round-trip turns a 0.5 weight into ~0.21 in the shader, which collapses
	// the cross-fade into a hard line exactly at the biome border.
	const float VertexWeights[4] = {
		static_cast<float>(CornerBlendWeights.X),
		static_cast<float>(CornerBlendWeights.Y),
		static_cast<float>(CornerBlendWeights.Z),
		static_cast<float>(CornerBlendWeights.W)
	};

	// Baked ambient occlusion: for each vertex, check the 3 blocks adjacent to that vertex
	// (in the plane perpendicular to the face normal). More solid neighbours = darker.
	// Standard voxel AO: count solid neighbours among the 3 adjacent blocks.
	auto IsSolidAt = [&](int32 VX, int32 VY, int32 VZ) -> bool
	{
		if (VX < 0 || VX >= CHUNK_SIZE_X || VY < 0 || VY >= CHUNK_SIZE_Y || VZ < 0 || VZ >= ChunkHeight)
		{
			// Out of chunk: query world generator if available
			if (WorldGenerator.IsValid())
			{
				uint8 BlockID = 0;
				int32 WorldX = ChunkCoord.X * CHUNK_SIZE_X + VX;
				int32 WorldY = ChunkCoord.Y * CHUNK_SIZE_Y + VY;
				if (WorldGenerator->GetVoxelAt(WorldX, WorldY, VZ, BlockID))
				{
					return BlockID != 0;
				}
			}
			// Unknown neighbour: treat as air (no AO darkening)
			return false;
		}
		return BlockData[GetBlockIndex(VX, VY, VZ)] != 0;
	};

	// Determine the 3 neighbour offsets for each of the 4 vertices based on face normal.
	// For each vertex, we check: side1, side2, and diagonal (side1+side2).
	int32 NX = 0, NY = 0, NZ = 0;
	switch (Face)
	{
	case EBlockFace::Top:    NZ = 1; break;  // +Z, neighbours above
	case EBlockFace::Bottom: NZ = -1; break; // -Z, neighbours below
	case EBlockFace::North:  NX = 1; break;  // +X
	case EBlockFace::South:  NX = -1; break; // -X
	case EBlockFace::East:   NY = 1; break;  // +Y
	case EBlockFace::West:   NY = -1; break; // -Y
	}

	// Base block position in voxel coords
	const int32 BaseX = FMath::RoundToInt(BlockPos.X / BlockScale);
	const int32 BaseY = FMath::RoundToInt(BlockPos.Y / BlockScale);
	const int32 BaseZ = FMath::RoundToInt(BlockPos.Z / BlockScale);

	// For each vertex, the two perpendicular directions
	FVector2D Perp1, Perp2;
	switch (Face)
	{
	case EBlockFace::Top:
	case EBlockFace::Bottom:
		Perp1 = FVector2D(1.0f, 0.0f); // X
		Perp2 = FVector2D(0.0f, 1.0f); // Y
		break;
	case EBlockFace::North:
	case EBlockFace::South:
		Perp1 = FVector2D(0.0f, 1.0f); // Y
		Perp2 = FVector2D(0.0f, 0.0f); // Z (handled below)
		break;
	case EBlockFace::East:
	case EBlockFace::West:
		Perp1 = FVector2D(1.0f, 0.0f); // X
		Perp2 = FVector2D(0.0f, 0.0f); // Z (handled below)
		break;
	}

	// Simplified AO: for each vertex, check the block in the face normal direction
	// at the vertex corner. If solid, darken.
	float AOValues[4];
	for (int32 Index = 0; Index < 4; ++Index)
	{
		// Vertex corner offsets (0 or 1 in each perpendicular axis)
		int32 CX = (Index == 1 || Index == 2) ? 1 : 0;
		int32 CY = (Index == 2 || Index == 3) ? 1 : 0;

		// The 3 adjacent blocks for this vertex
		int32 SX1 = BaseX + (CX == 0 ? -1 : 0) * (Face == EBlockFace::North || Face == EBlockFace::South ? 0 : 1);
		int32 SY1 = BaseY + (CY == 0 ? -1 : 0) * (Face == EBlockFace::East || Face == EBlockFace::West ? 0 : 1);
		int32 SZ1 = BaseZ;

		// Simplified: just check the block directly above/below the vertex
		bool bSolid1 = IsSolidAt(BaseX + CX, BaseY + CY, BaseZ + NZ);
		bool bSolid2 = IsSolidAt(BaseX + (CX == 0 ? -1 : CX), BaseY + CY, BaseZ);
		bool bSolid3 = IsSolidAt(BaseX + CX, BaseY + (CY == 0 ? -1 : CY), BaseZ);

		int32 SolidCount = (bSolid1 ? 1 : 0) + (bSolid2 ? 1 : 0) + (bSolid3 ? 1 : 0);
		// 0 solid = 1.0 (bright), 3 solid = 0.25 (dark)
		AOValues[Index] = 1.0f - (static_cast<float>(SolidCount) / 3.0f) * 0.75f;
	}

	for (int32 Index = 0; Index < 4; ++Index)
	{
		MeshData.VertexColors.Add(FLinearColor(TexSlice, WindWeight, FMath::Clamp(VertexWeights[Index], 0.0f, 1.0f), AOValues[Index]));
	}
}

void FVoxelMesher::GenerateMeshData(FChunkMeshData& OutSolidMeshData, FChunkMeshData& OutNonSolidMeshData) const
{
	OutSolidMeshData.Reset();
	OutNonSolidMeshData.Reset();

	// Precompute smooth biome surface weights for this chunk plus a one-column border.
	// Face corners sample this grid, so the cross-fade interpolates continuously from
	// block to block instead of banding on the voxel grid. The generator computes the
	// whole grid at once so the expensive field samples are shared.
	constexpr int32 GridStride = CHUNK_SIZE_X + 1;
	const bool bUseSurfaceBlending = bEnableTopTextureBlending && WorldGenerator.IsValid();

	TArray<float> GrassWeights;
	TArray<float> SandWeights;
	TArray<float> StoneWeights;

	if (bUseSurfaceBlending)
	{
		WorldGenerator->GetSurfaceMaterialWeightGrid(
			ChunkCoord.X * CHUNK_SIZE_X,
			ChunkCoord.Y * CHUNK_SIZE_Y,
			CHUNK_SIZE_X,
			CHUNK_SIZE_Y,
			GrassWeights,
			SandWeights,
			StoneWeights);
	}

	// Highest solid block per column. The biome cross-fade is a surface effect, so the
	// mesh keeps cave walls, cliff faces and deep stone out of it â€” otherwise a block of
	// stone forty layers down would fade halfway toward grass.
	TArray<int32> ColumnTopZ;
	if (bUseSurfaceBlending)
	{
		ColumnTopZ.SetNumUninitialized(CHUNK_SIZE_X * CHUNK_SIZE_Y);
		for (int32 CY = 0; CY < CHUNK_SIZE_Y; ++CY)
		{
			for (int32 CX = 0; CX < CHUNK_SIZE_X; ++CX)
			{
				int32 TopZ = 0;
				for (int32 CZ = ChunkHeight - 1; CZ >= 0; --CZ)
				{
					if (BlockData[GetBlockIndex(CX, CY, CZ)] != 0)
					{
						TopZ = CZ;
						break;
					}
				}
				ColumnTopZ[CY * CHUNK_SIZE_X + CX] = TopZ;
			}
		}
	}

	int32 MaxSolidZ = 0;
	for (const uint8 ColumnTop : Snapshot.HeightMap)
	{
		MaxSolidZ = FMath::Max(MaxSolidZ, static_cast<int32>(ColumnTop));
	}
	const int32 MaxMeshZ = FMath::Min(ChunkHeight - 1, MaxSolidZ + 2);

	for (int32 Z = 0; Z <= MaxMeshZ; ++Z)
	{
		for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
		{
			for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
			{
				const uint8 BlockID = BlockData[GetBlockIndex(X, Y, Z)];
				if (BlockID == 0) // Air
				{
					continue;
				}

				// 1. Fetch rotation metadata (0 = North/Default, 1 = East, 2 = South, 3 = West)
				uint8 Meta = 0;
				if (const uint8* FoundMeta = BlockMetadata.Find(GetBlockIndex(X, Y, Z)))
				{
					Meta = *FoundMeta;
				}

				const FVector BlockPos(
					static_cast<float>(X) * BlockScale,
					static_cast<float>(Y) * BlockScale,
					static_cast<float>(Z) * BlockScale
				);

				// 2. Helper to trick GetTextureForBlock into returning the correct rotated side
				auto GetLocalFace = [](EBlockFace WorldFace, uint8 Rotation) -> EBlockFace
					{
						if (WorldFace == EBlockFace::Top || WorldFace == EBlockFace::Bottom || Rotation == 0) return WorldFace;

						static const EBlockFace OrderedFaces[4] = { EBlockFace::North, EBlockFace::East, EBlockFace::South, EBlockFace::West };
						int32 FaceIdx = 0;
						if (WorldFace == EBlockFace::East) FaceIdx = 1;
						else if (WorldFace == EBlockFace::South) FaceIdx = 2;
						else if (WorldFace == EBlockFace::West) FaceIdx = 3;

						// Reverse the shift to map the world face back to the block's local texture face
						const int32 LocalIdx = (FaceIdx - Rotation + 4) % 4;
						return OrderedFaces[LocalIdx];
					};

				// Determine which mesh buffer to write to based on block solidity
				const bool bIsNonSolid = FBlockHelpers::IsNonSolidBlock(BlockID);
				FChunkMeshData& TargetMeshData = bIsNonSolid ? OutNonSolidMeshData : OutSolidMeshData;

				// Special mesh for Torches: crossed vertical diagonal planes
				if (BlockID == static_cast<uint8>(EBlockType::Torch))
				{
					const int32 Tex = WorldGenerator.IsValid() ? WorldGenerator->GetTextureForBlock(BlockID, EBlockFace::North) : 36;
					AddTorchMesh(TargetMeshData, BlockPos, Tex);
					continue;
				}

				// --- Biome cross-fade -------------------------------------------------
				// Decide once per block which neighbouring surface material it should fade
				// toward, then reuse the per-corner weights for every face. Sides blend too,
				// so the fade does not stop at the edge of the top face on cliffs and steps.
				uint8 BlendTargetBlockID = 0;
				FVector4 CornerWeights(0.0f, 0.0f, 0.0f, 0.0f);

				if (bUseSurfaceBlending && Z + 3 >= ColumnTopZ[Y * CHUNK_SIZE_X + X])
				{
					// Which of the three natural surface materials does this block belong to?
					int32 OwnIndex = -1;
					switch (static_cast<EBlockType>(BlockID))
					{
					case EBlockType::Grass:
					case EBlockType::Dirt:
						OwnIndex = 0;
						break;
					case EBlockType::Sand:
						OwnIndex = 1;
						break;
					case EBlockType::Stone:
						OwnIndex = 2;
						break;
					default:
						break;
					}

					if (OwnIndex >= 0)
					{
						// Rock only becomes a surface material above 65% of the world height (see
						// AWorldGenerator::GenerateChunkData), so gate the stone field by altitude
						// to avoid tinting low-altitude grass hills with rock.
						const float StoneMinZ = static_cast<float>(ChunkHeight) * 0.65f;
						const float StoneAltitude = FMath::SmoothStep(StoneMinZ - 6.0f, StoneMinZ + 6.0f, static_cast<float>(Z));

						// Per-column normalized surface weights with the altitude gate applied.
						auto WeightsAt = [&](int32 CX, int32 CY, float& OutGrass, float& OutSand, float& OutStone)
						{
							const int32 GridIndex = (CY * GridStride) + CX;
							OutGrass = GrassWeights[GridIndex];
							OutSand = SandWeights[GridIndex];
							OutStone = StoneWeights[GridIndex] * StoneAltitude;

							const float Total = OutGrass + OutSand + OutStone;
							if (Total > KINDA_SMALL_NUMBER)
							{
								const float Inv = 1.0f / Total;
								OutGrass *= Inv;
								OutSand *= Inv;
								OutStone *= Inv;
							}
						};

						float OwnWeights[3] = { 0.0f, 0.0f, 0.0f };
						WeightsAt(X, Y, OwnWeights[0], OwnWeights[1], OwnWeights[2]);

						// Strongest *other* material is the cross-fade target.
						int32 TargetIndex = -1;
						float BestWeight = 0.0f;
						for (int32 Index = 0; Index < 3; ++Index)
						{
							if (Index != OwnIndex && OwnWeights[Index] > BestWeight)
							{
								BestWeight = OwnWeights[Index];
								TargetIndex = Index;
							}
						}

						if (TargetIndex >= 0 && BestWeight > 0.002f)
						{
							static const EBlockType SurfaceBlocks[3] = { EBlockType::Grass, EBlockType::Sand, EBlockType::Stone };
							BlendTargetBlockID = static_cast<uint8>(SurfaceBlocks[TargetIndex]);

							// BiomeBlendStrength is already folded into the weights by
							// GetSurfaceMaterialWeights(), so it is not applied again here.
							auto WeightAt = [&](int32 CX, int32 CY) -> float
							{
								float Grass = 0.0f;
								float Sand = 0.0f;
								float Stone = 0.0f;
								WeightsAt(CX, CY, Grass, Sand, Stone);

								const float Column[3] = { Grass, Sand, Stone };
								// Cap at 0.5 so the block's own texture always stays dominant and the
								// transition is symmetric on both sides of a biome border.
								return FMath::Clamp(Column[TargetIndex], 0.0f, 0.5f);
							};

							CornerWeights = FVector4(
								WeightAt(X, Y),
								WeightAt(X + 1, Y),
								WeightAt(X + 1, Y + 1),
								WeightAt(X, Y + 1));
						}
					}
				}

				// Secondary texture for a face: same face of the cross-fade target block.
				auto BlendTexFor = [&](EBlockFace Face) -> int32
				{
					if (BlendTargetBlockID != 0 && WorldGenerator.IsValid())
					{
						return WorldGenerator->GetTextureForBlock(BlendTargetBlockID, Face);
					}
					return -1;
				};

				// Standard Cube Faces:
				// Top (+Z)
				if (ShouldRenderFace(BlockID, X, Y, Z + 1))
				{
					const int32 Tex = WorldGenerator.IsValid() ? WorldGenerator->GetTextureForBlock(BlockID, EBlockFace::Top) : 0;
					const int32 BlendTex = BlendTexFor(EBlockFace::Top);
					AddFace(TargetMeshData, BlockPos, EBlockFace::Top, BlockID, Tex, (BlendTex >= 0) ? BlendTex : Tex, CornerWeights);
				}

				// Bottom (-Z)
				if (ShouldRenderFace(BlockID, X, Y, Z - 1))
				{
					const int32 Tex = WorldGenerator.IsValid() ? WorldGenerator->GetTextureForBlock(BlockID, EBlockFace::Bottom) : 0;
					const int32 BlendTex = BlendTexFor(EBlockFace::Bottom);
					AddFace(TargetMeshData, BlockPos, EBlockFace::Bottom, BlockID, Tex, (BlendTex >= 0) ? BlendTex : Tex, CornerWeights);
				}

				// North (+X)
				if (ShouldRenderFace(BlockID, X + 1, Y, Z))
				{
					const int32 Tex = WorldGenerator.IsValid() ? WorldGenerator->GetTextureForBlock(BlockID, GetLocalFace(EBlockFace::North, Meta)) : 0;
					const int32 BlendTex = BlendTexFor(EBlockFace::North);
					AddFace(TargetMeshData, BlockPos, EBlockFace::North, BlockID, Tex, (BlendTex >= 0) ? BlendTex : Tex, CornerWeights);
				}

				// South (-X)
				if (ShouldRenderFace(BlockID, X - 1, Y, Z))
				{
					const int32 Tex = WorldGenerator.IsValid() ? WorldGenerator->GetTextureForBlock(BlockID, GetLocalFace(EBlockFace::South, Meta)) : 0;
					const int32 BlendTex = BlendTexFor(EBlockFace::South);
					AddFace(TargetMeshData, BlockPos, EBlockFace::South, BlockID, Tex, (BlendTex >= 0) ? BlendTex : Tex, CornerWeights);
				}

				// East (+Y)
				if (ShouldRenderFace(BlockID, X, Y + 1, Z))
				{
					const int32 Tex = WorldGenerator.IsValid() ? WorldGenerator->GetTextureForBlock(BlockID, GetLocalFace(EBlockFace::East, Meta)) : 0;
					const int32 BlendTex = BlendTexFor(EBlockFace::East);
					AddFace(TargetMeshData, BlockPos, EBlockFace::East, BlockID, Tex, (BlendTex >= 0) ? BlendTex : Tex, CornerWeights);
				}

				// West (-Y)
				if (ShouldRenderFace(BlockID, X, Y - 1, Z))
				{
					const int32 Tex = WorldGenerator.IsValid() ? WorldGenerator->GetTextureForBlock(BlockID, GetLocalFace(EBlockFace::West, Meta)) : 0;
					const int32 BlendTex = BlendTexFor(EBlockFace::West);
					AddFace(TargetMeshData, BlockPos, EBlockFace::West, BlockID, Tex, (BlendTex >= 0) ? BlendTex : Tex, CornerWeights);
				}
			}
		}
	}
}

void FVoxelMesher::AddTorchMesh(
	FChunkMeshData& MeshData,
	const FVector& BlockPos,
	int32 TextureIndex
) const
{
	const float S = BlockScale;
	// Crossed vertical diagonal quads in the center of the voxel (Minecraft style)
	const FVector Bottom1_A = BlockPos + FVector(S * 0.15f, S * 0.15f, 0.0f);
	const FVector Bottom1_B = BlockPos + FVector(S * 0.85f, S * 0.85f, 0.0f);
	const FVector Top1_A    = BlockPos + FVector(S * 0.15f, S * 0.15f, S * 0.80f);
	const FVector Top1_B    = BlockPos + FVector(S * 0.85f, S * 0.85f, S * 0.80f);

	const FVector Bottom2_A = BlockPos + FVector(S * 0.15f, S * 0.85f, 0.0f);
	const FVector Bottom2_B = BlockPos + FVector(S * 0.85f, S * 0.15f, 0.0f);
	const FVector Top2_A    = BlockPos + FVector(S * 0.15f, S * 0.85f, S * 0.80f);
	const FVector Top2_B    = BlockPos + FVector(S * 0.85f, S * 0.15f, S * 0.80f);

	auto AddDoubleSidedQuad = [&](const FVector& V0, const FVector& V1, const FVector& V2, const FVector& V3, const FVector& Normal)
	{
		const int32 StartIdx = MeshData.Vertices.Num();
		MeshData.Vertices.Add(V0);
		MeshData.Vertices.Add(V1);
		MeshData.Vertices.Add(V2);
		MeshData.Vertices.Add(V3);

		// Front face CCW
		MeshData.Triangles.Add(StartIdx + 0);
		MeshData.Triangles.Add(StartIdx + 2);
		MeshData.Triangles.Add(StartIdx + 1);
		MeshData.Triangles.Add(StartIdx + 0);
		MeshData.Triangles.Add(StartIdx + 3);
		MeshData.Triangles.Add(StartIdx + 2);

		// Back face CW (visible from reverse)
		MeshData.Triangles.Add(StartIdx + 0);
		MeshData.Triangles.Add(StartIdx + 1);
		MeshData.Triangles.Add(StartIdx + 2);
		MeshData.Triangles.Add(StartIdx + 0);
		MeshData.Triangles.Add(StartIdx + 2);
		MeshData.Triangles.Add(StartIdx + 3);

		MeshData.Normals.Add(Normal);
		MeshData.Normals.Add(Normal);
		MeshData.Normals.Add(Normal);
		MeshData.Normals.Add(Normal);

		MeshData.UV0.Add(FVector2D(0.0f, 1.0f));
		MeshData.UV0.Add(FVector2D(1.0f, 1.0f));
		MeshData.UV0.Add(FVector2D(1.0f, 0.0f));
		MeshData.UV0.Add(FVector2D(0.0f, 0.0f));

		const float TexSlice = static_cast<float>(TextureIndex);
		MeshData.UV1.Add(FVector2D(TexSlice, 0.0f));
		MeshData.UV1.Add(FVector2D(TexSlice, 0.0f));
		MeshData.UV1.Add(FVector2D(TexSlice, 0.0f));
		MeshData.UV1.Add(FVector2D(TexSlice, 0.0f));

		const FLinearColor VColor(TexSlice, 0.0f, 0.0f, 1.0f);
		MeshData.VertexColors.Add(VColor);
		MeshData.VertexColors.Add(VColor);
		MeshData.VertexColors.Add(VColor);
		MeshData.VertexColors.Add(VColor);

		const FProcMeshTangent Tangent(FVector(1.0f, 0.0f, 0.0f), false);
		MeshData.Tangents.Add(Tangent);
		MeshData.Tangents.Add(Tangent);
		MeshData.Tangents.Add(Tangent);
		MeshData.Tangents.Add(Tangent);
	};

	const FVector Normal1 = FVector(-1.0f, 1.0f, 0.0f).GetSafeNormal();
	const FVector Normal2 = FVector(1.0f, 1.0f, 0.0f).GetSafeNormal();

	AddDoubleSidedQuad(Bottom1_A, Bottom1_B, Top1_B, Top1_A, Normal1);
	AddDoubleSidedQuad(Bottom2_A, Bottom2_B, Top2_B, Top2_A, Normal2);
}

