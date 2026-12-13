#include "ChunkActor.h"

namespace
{
	/**
	 * Chaos logs one warning per degenerate triangle while cooking collision. Some runtime
	 * chunk meshes contain collapsed triangles; filter them before they reach the component.
	 * Returns true only when at least one triangle was removed and OutTriangles was filled.
	 */
	bool SanitizeMeshTriangles(
		const TArray<FVector>& Vertices,
		const TArray<int32>& Triangles,
		TArray<int32>& OutTriangles,
		int32& OutRemoved)
	{
		OutRemoved = 0;
		OutTriangles.Reset();

		for (int32 Index = 0; Index + 2 < Triangles.Num(); Index += 3)
		{
			const int32 I0 = Triangles[Index + 0];
			const int32 I1 = Triangles[Index + 1];
			const int32 I2 = Triangles[Index + 2];
			const bool bValid = Vertices.IsValidIndex(I0)
				&& Vertices.IsValidIndex(I1)
				&& Vertices.IsValidIndex(I2);
			if (bValid)
			{
				const FVector A = Vertices[I0];
				const FVector B = Vertices[I1];
				const FVector C = Vertices[I2];
				if (FVector::CrossProduct(B - A, C - A).SizeSquared() > 1.0e-4f)
				{
					continue;
				}
			}
			++OutRemoved;
		}

		if (OutRemoved == 0)
		{
			return false;
		}

		OutTriangles.Reserve(Triangles.Num() - OutRemoved * 3);
		OutRemoved = 0;
		for (int32 Index = 0; Index + 2 < Triangles.Num(); Index += 3)
		{
			const int32 I0 = Triangles[Index + 0];
			const int32 I1 = Triangles[Index + 1];
			const int32 I2 = Triangles[Index + 2];
			const bool bValid = Vertices.IsValidIndex(I0)
				&& Vertices.IsValidIndex(I1)
				&& Vertices.IsValidIndex(I2);
			if (bValid)
			{
				const FVector A = Vertices[I0];
				const FVector B = Vertices[I1];
				const FVector C = Vertices[I2];
				if (FVector::CrossProduct(B - A, C - A).SizeSquared() > 1.0e-4f)
				{
					OutTriangles.Add(I0);
					OutTriangles.Add(I1);
					OutTriangles.Add(I2);
					continue;
				}
			}
			++OutRemoved;
		}

		return true;
	}
}

#include "World/VoxelCollisionMesher.h"
#include "World/VoxelLightSources.h"
#include "World/VoxelMesher.h"

static TAutoConsoleVariable<int32> CVarSnapshotMesher(
	TEXT("mdw.Voxel.SnapshotMesher"),
	0,
	TEXT("Use the pure snapshot mesher synchronously on the Game Thread (0 = legacy mesher)."),
	ECVF_Default);
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "WorldGenerator.h"
#include "MiningQueueSystem.h"
#include "BaublesSystem.h"
#include "Components/PointLightComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/IconLibrary.h"

AChunkActor::AChunkActor()
{
	PrimaryActorTick.bCanEverTick = false;

	// Render mesh for solid blocks. Collision lives on CollisionMesh: feeding the AO/UV render
	// mesh to Chaos made every chunk cook proportional to all 1x1 render faces.
	ProceduralMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ProceduralMesh"));
	RootComponent = ProceduralMesh;
	ProceduralMesh->bUseAsyncCooking = false;
	ProceduralMesh->bUseComplexAsSimpleCollision = false;
	ProceduralMesh->SetCastShadow(true);
	ProceduralMesh->bAffectDistanceFieldLighting = false;
	ProceduralMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Separate mesh for non-solid blocks (torches, seeds) — trace-only collision
	NonSolidMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("NonSolidMesh"));
	NonSolidMesh->SetupAttachment(RootComponent);
	NonSolidMesh->bUseAsyncCooking = true;
	NonSolidMesh->bUseComplexAsSimpleCollision = true;
	NonSolidMesh->SetCastShadow(true);
	NonSolidMesh->bAffectDistanceFieldLighting = false;
	NonSolidMesh->SetCollisionObjectType(ECC_WorldStatic);
	NonSolidMesh->SetCollisionResponseToAllChannels(ECR_Block);    // Line traces (ECC_WorldStatic) hit this
	NonSolidMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);        // Players walk through
	NonSolidMesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Overlap); // Physics objects pass through
	NonSolidMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly); // No physics simulation, trace-only

	// Invisible collision mesh: greedy-merged solid faces, rendered by ProceduralMesh instead.
	CollisionMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CollisionMesh"));
	CollisionMesh->SetupAttachment(RootComponent);
	CollisionMesh->bUseAsyncCooking = false; // the dedicated mesh is cheap enough to cook synchronously
	CollisionMesh->bUseComplexAsSimpleCollision = true;
	CollisionMesh->SetVisibility(false);
	CollisionMesh->SetCastShadow(false);
	CollisionMesh->bAffectDistanceFieldLighting = false;
	CollisionMesh->SetGenerateOverlapEvents(false);
	CollisionMesh->SetCollisionObjectType(ECC_WorldStatic);
	CollisionMesh->SetCollisionResponseToAllChannels(ECR_Block);
	CollisionMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

	// Hard asset reference for cooker & standalone builds
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MatFinder(TEXT("/Game/Materials/M_Global.M_Global"));
	if (MatFinder.Succeeded())
	{
		DefaultTerrainMaterial = MatFinder.Object;
	}
}

void AChunkActor::BeginPlay()
{
	Super::BeginPlay();
}

void AChunkActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearTorchLights();
	Super::EndPlay(EndPlayReason);
}

void AChunkActor::InitializeChunk(const FChunkCoord& InCoord, int32 InHeight, float InScale, AWorldGenerator* InWorldGen)
{
	ChunkCoord = InCoord;
	ChunkHeight = InHeight;
	BlockScale = InScale;
	WorldGenerator = InWorldGen;

	BlockData.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y * ChunkHeight);
	PendingBlockData.Reset();
	bHasPendingData = false;
	bHasGeneratedData = false;
	HeightMap.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y);
	bLightSourcesDirty = true;
	// The cave mask is allocated lazily by SetCaveTag(); a recycled chunk must not keep the tags
	// of the previous generation.
	CaveTag.Reset();

	SetActorLocation(FVector(
		static_cast<float>(ChunkCoord.X * CHUNK_SIZE_X) * BlockScale,
		static_cast<float>(ChunkCoord.Y * CHUNK_SIZE_Y) * BlockScale,
		0.0f
	));
}

uint8 AChunkActor::GetBlock(int32 X, int32 Y, int32 Z) const
{
	if (!IsValidCoord(X, Y, Z))
	{
		return 0;
	}
	// During async generation, data lives in PendingBlockData; read from it if available.
	const TArray<uint8>& SourceData = (bHasPendingData && PendingBlockData.Num() > 0) ? PendingBlockData : BlockData;
	const int32 Index = GetBlockIndex(X, Y, Z);
	if (SourceData.IsValidIndex(Index))
	{
		return SourceData[Index];
	}
	return 0;
}

uint8 AChunkActor::GetBlockMeta(int32 X, int32 Y, int32 Z) const
{
	if (!IsValidCoord(X, Y, Z))
	{
		return 0;
	}

	// `SetBlockWithMeta(..., 0)` removes the entry, so "absent" and "floor mount" are the same
	// value. Never invent a meta here: the renderer decodes 0 as a floor torch.
	return BlockMetadata.FindRef(GetBlockIndex(X, Y, Z));
}

void AChunkActor::SetCaveTag(int32 X, int32 Y, int32 Z, uint8 Archetype)
{
	if (!IsValidCoord(X, Y, Z))
	{
		return;
	}

	const int32 Total = CHUNK_SIZE_X * CHUNK_SIZE_Y * ChunkHeight;
	if (CaveTag.Num() != Total)
	{
		CaveTag.SetNumZeroed(Total);
	}

	CaveTag[GetBlockIndex(X, Y, Z)] = Archetype;
}

uint8 AChunkActor::GetCaveTag(int32 X, int32 Y, int32 Z) const
{
	if (!IsValidCoord(X, Y, Z) || CaveTag.Num() == 0)
	{
		return 0;
	}

	const int32 Index = GetBlockIndex(X, Y, Z);
	return CaveTag.IsValidIndex(Index) ? CaveTag[Index] : 0;
}

void AChunkActor::SetBlock(int32 X, int32 Y, int32 Z, uint8 BlockID)
{
	if (IsValidCoord(X, Y, Z))
	{
		BlockData[GetBlockIndex(X, Y, Z)] = BlockID;
		bIsModified = true;
		bLightSourcesDirty = true;
		++DataRevision;

		const int32 Column = Y * CHUNK_SIZE_X + X;
		if (BlockID != 0
			&& !FBlockHelpers::IsNonSolidBlock(BlockID)
			&& Z > HeightMap[Column])
		{
			HeightMap[Column] = static_cast<uint8>(Z);
		}
		else if (Z >= HeightMap[Column])
		{
			RefreshHeightColumn(X, Y);
		}
	}
}

int32 AChunkActor::GetHeightAt(const int32 X, const int32 Y) const
{
	if (X < 0 || X >= CHUNK_SIZE_X || Y < 0 || Y >= CHUNK_SIZE_Y || HeightMap.Num() != CHUNK_SIZE_X * CHUNK_SIZE_Y)
	{
		return -1;
	}
	return HeightMap[Y * CHUNK_SIZE_X + X];
}

FVoxelChunkSnapshot AChunkActor::CaptureSnapshot() const
{
	FVoxelChunkSnapshot Snapshot;
	Snapshot.Coord = ChunkCoord;
	Snapshot.Height = ChunkHeight;
	Snapshot.BlockScale = BlockScale;
	Snapshot.DataRevision = DataRevision;
	Snapshot.bIsModified = bIsModified;
	Snapshot.Blocks = BlockData;
	Snapshot.HeightMap = HeightMap;
	Snapshot.Metadata = BlockMetadata;
	return Snapshot;
}

FVoxelChunkSnapshot AChunkActor::BuildMeshSnapshot() const
{
	FVoxelChunkSnapshot Snapshot = CaptureSnapshot();
	Snapshot.bHasWorldTables = WorldGenerator.IsValid();
	Snapshot.bEnableSurfaceBlending = bEnableTopTextureBlending && Snapshot.bHasWorldTables;
	Snapshot.bStochasticTopUVs = bStochasticTopUVs;

	constexpr int32 Padded = FVoxelChunkSnapshot::PaddedWidth;
	Snapshot.PaddedBlocks.SetNumZeroed(Padded * Padded * ChunkHeight);
	const bool bHasWorld = WorldGenerator.IsValid();
	const int32 BaseX = ChunkCoord.X * CHUNK_SIZE_X;
	const int32 BaseY = ChunkCoord.Y * CHUNK_SIZE_Y;

	// Terrain tops out near 77 blocks, but the chunk storage is 192. Sampling the border up to
	// the last solid column (+2 for torches/plants) avoids ~60% of the world queries.
	int32 MaxSolidZ = 0;
	for (const uint8 ColumnTop : HeightMap)
	{
		MaxSolidZ = FMath::Max(MaxSolidZ, static_cast<int32>(ColumnTop));
	}
	const int32 MaxSampleZ = FMath::Min(ChunkHeight - 1, MaxSolidZ + 2);

	for (int32 Z = 0; Z <= MaxSampleZ; ++Z)
	{
		uint8* PaddedZ = Snapshot.PaddedBlocks.GetData() + Z * Padded * Padded;

		// Interior rows are a straight 16-byte copy: X + Y*16 + Z*256 is contiguous in X.
		for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
		{
			FMemory::Memcpy(
				PaddedZ + (Y + 1) * Padded + 1,
				BlockData.GetData() + GetBlockIndex(0, Y, Z),
				CHUNK_SIZE_X);
		}

		if (!bHasWorld)
		{
			continue;
		}

		// One-block X/Y border for cross-chunk faces and AO. Only the border is sampled
		// through the world, not the full 18x18xHeight volume.
		for (int32 Y = -1; Y <= CHUNK_SIZE_Y; ++Y)
		{
			uint8 WestBlock = 0;
			uint8 EastBlock = 0;
			WorldGenerator->GetVoxelAt(BaseX - 1, BaseY + Y, Z, WestBlock);
			WorldGenerator->GetVoxelAt(BaseX + CHUNK_SIZE_X, BaseY + Y, Z, EastBlock);
			PaddedZ[(Y + 1) * Padded] = WestBlock;
			PaddedZ[(Y + 1) * Padded + Padded - 1] = EastBlock;
		}
		for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
		{
			uint8 SouthBlock = 0;
			uint8 NorthBlock = 0;
			WorldGenerator->GetVoxelAt(BaseX + X, BaseY - 1, Z, SouthBlock);
			WorldGenerator->GetVoxelAt(BaseX + X, BaseY + CHUNK_SIZE_Y, Z, NorthBlock);
			PaddedZ[X + 1] = SouthBlock;
			PaddedZ[(Padded - 1) * Padded + X + 1] = NorthBlock;
		}

		// Four diagonal corners for vertex AO.
		for (const FIntPoint Corner : { FIntPoint(-1, -1), FIntPoint(CHUNK_SIZE_X, -1),
			FIntPoint(-1, CHUNK_SIZE_Y), FIntPoint(CHUNK_SIZE_X, CHUNK_SIZE_Y) })
		{
			uint8 CornerBlock = 0;
			WorldGenerator->GetVoxelAt(BaseX + Corner.X, BaseY + Corner.Y, Z, CornerBlock);
			PaddedZ[(Corner.X + 1) + (Corner.Y + 1) * Padded] = CornerBlock;
		}
	}

	if (Snapshot.bHasWorldTables)
	{
		WorldGenerator->GetMeshLookupTables(
			Snapshot.FaceTextures,
			Snapshot.TransparentBlocks,
			Snapshot.IsotropicBlocks);
	}
	else
	{
		Snapshot.FaceTextures.SetNumZeroed(32 * 6);
		Snapshot.TransparentBlocks.SetNumZeroed(32);
		Snapshot.IsotropicBlocks.SetNumZeroed(32);
	}

	if (Snapshot.bEnableSurfaceBlending)
	{
		WorldGenerator->GetSurfaceMaterialWeightGrid(
			ChunkCoord.X * CHUNK_SIZE_X,
			ChunkCoord.Y * CHUNK_SIZE_Y,
			CHUNK_SIZE_X,
			CHUNK_SIZE_Y,
			Snapshot.GrassWeights,
			Snapshot.SandWeights,
			Snapshot.StoneWeights);
	}

	return Snapshot;
}

bool AChunkActor::ApplyMeshResult(
	const FChunkMeshData& InSolidMeshData,
	const FChunkMeshData& InNonSolidMeshData,
	const FChunkMeshData& InCollisionMeshData,
	const TArray<FVoxelLightSource>& InLightSources,
	const int32 InRevision)
{
	if (InRevision != DataRevision)
	{
		return false;
	}
	SetLightSources(InLightSources);
	ApplyMeshData(InSolidMeshData, InNonSolidMeshData, InCollisionMeshData);
	return true;
}

void AChunkActor::SetLightSources(const TArray<FVoxelLightSource>& InSources)
{
	LightSources = InSources;
}

bool AChunkActor::HasLightSourceNear(
	const FIntVector& Voxel,
	const int32 RadiusBlocks,
	const uint8 BlockID) const
{
	if (RadiusBlocks <= 0)
	{
		return false;
	}

	const int32 RadiusSquared = RadiusBlocks * RadiusBlocks;
	for (const FVoxelLightSource& Source : LightSources)
	{
		if (Source.BlockID != BlockID)
		{
			continue;
		}
		const FIntVector Delta = Source.Position - Voxel;
		if (Delta.X * Delta.X + Delta.Y * Delta.Y + Delta.Z * Delta.Z <= RadiusSquared)
		{
			return true;
		}
	}
	return false;
}

bool AChunkActor::IsSkyExposedAbove(
	const int32 LocalX,
	const int32 LocalY,
	const int32 LocalZ) const
{
	if (LocalX < 0 || LocalX >= CHUNK_SIZE_X
		|| LocalY < 0 || LocalY >= CHUNK_SIZE_Y
		|| LocalZ < 0 || LocalZ >= ChunkHeight
		|| BlockData.Num() != CHUNK_SIZE_X * CHUNK_SIZE_Y * ChunkHeight)
	{
		return true;
	}

	for (int32 Z = LocalZ + 1; Z < ChunkHeight; ++Z)
	{
		const uint8 BlockID = BlockData[GetBlockIndex(LocalX, LocalY, Z)];
		if (BlockID != 0 && !FBlockHelpers::IsNonSolidBlock(BlockID))
		{
			return false;
		}
	}
	return true;
}

bool AChunkActor::ApplySnapshot(const FVoxelChunkSnapshot& Snapshot)
{
	if (!Snapshot.IsValid()
		|| Snapshot.Coord != ChunkCoord
		|| Snapshot.Height != ChunkHeight)
	{
		return false;
	}

	// Stale worker output: the live chunk has already moved past the input revision.
	if (Snapshot.DataRevision < DataRevision)
	{
		return false;
	}

	BlockData = Snapshot.Blocks;
	HeightMap = Snapshot.HeightMap;
	BlockMetadata = Snapshot.Metadata;
	bIsModified = Snapshot.bIsModified;
	DataRevision = Snapshot.DataRevision;

	// A published snapshot supersedes any generation buffer that was still pending.
	PendingBlockData.Reset();
	bHasPendingData = false;
	return true;
}

void AChunkActor::RefreshHeightColumn(const int32 X, const int32 Y)
{
	if (X < 0 || X >= CHUNK_SIZE_X || Y < 0 || Y >= CHUNK_SIZE_Y)
	{
		return;
	}

	const int32 Column = Y * CHUNK_SIZE_X + X;
	const int32 StartZ = FMath::Clamp(static_cast<int32>(HeightMap[Column]), 0, ChunkHeight - 1);
	for (int32 Z = StartZ; Z >= 0; --Z)
	{
		const uint8 BlockID = BlockData[GetBlockIndex(X, Y, Z)];
		if (BlockID != 0 && !FBlockHelpers::IsNonSolidBlock(BlockID))
		{
			HeightMap[Column] = static_cast<uint8>(Z);
			return;
		}
	}
	HeightMap[Column] = 0;
}

void AChunkActor::SetBlockGenerated(int32 X, int32 Y, int32 Z, uint8 BlockID)
{
	if (IsValidCoord(X, Y, Z))
	{
		// Ensure the pending buffer is sized correctly.
		const int32 TotalSize = CHUNK_SIZE_X * CHUNK_SIZE_Y * ChunkHeight;
		if (PendingBlockData.Num() != TotalSize)
		{
			PendingBlockData.SetNumZeroed(TotalSize);
		}
		PendingBlockData[GetBlockIndex(X, Y, Z)] = BlockID;
		bHasPendingData = true;
	}
}

void AChunkActor::SetGeneratedBlocks(const TArray<uint8>& InBlocks)
{
	const int32 TotalSize = CHUNK_SIZE_X * CHUNK_SIZE_Y * ChunkHeight;
	if (InBlocks.Num() != TotalSize)
	{
		return;
	}
	PendingBlockData = InBlocks;
	bHasPendingData = true;
	bHasGeneratedData = true;
}

bool AChunkActor::HasCollisionSection() const
{
	return CollisionMesh != nullptr && CollisionMesh->GetNumSections() > 0;
}

int32 AChunkActor::GetMeshSectionCount() const
{
	int32 Count = 0;
	if (ProceduralMesh)
	{
		Count += ProceduralMesh->GetNumSections();
	}
	if (NonSolidMesh)
	{
		Count += NonSolidMesh->GetNumSections();
	}
	return Count;
}

bool AChunkActor::ShouldRenderFace(uint8 CurrentBlockID, int32 NeighborX, int32 NeighborY, int32 NeighborZ) const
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

void AChunkActor::SetBlockWithMeta(int32 X, int32 Y, int32 Z, uint8 BlockID, uint8 MetaRotation)
{
	if (IsValidCoord(X, Y, Z))
	{
		const int32 Index = GetBlockIndex(X, Y, Z);
		BlockData[Index] = BlockID;

		if (MetaRotation > 0)
		{
			BlockMetadata.Add(Index, MetaRotation);
		}
		else
		{
			BlockMetadata.Remove(Index);
		}

		bIsModified = true;
		bLightSourcesDirty = true;
		++DataRevision;

		const int32 Column = Y * CHUNK_SIZE_X + X;
		if (BlockID != 0
			&& !FBlockHelpers::IsNonSolidBlock(BlockID)
			&& Z > HeightMap[Column])
		{
			HeightMap[Column] = static_cast<uint8>(Z);
		}
		else if (Z >= HeightMap[Column])
		{
			RefreshHeightColumn(X, Y);
		}
	}
}

void AChunkActor::SetBlockWithMetaGenerated(int32 X, int32 Y, int32 Z, uint8 BlockID, uint8 MetaRotation)
{
	if (IsValidCoord(X, Y, Z))
	{
		const int32 TotalSize = CHUNK_SIZE_X * CHUNK_SIZE_Y * ChunkHeight;
		if (PendingBlockData.Num() != TotalSize)
		{
			PendingBlockData.SetNumZeroed(TotalSize);
		}
		const int32 Index = GetBlockIndex(X, Y, Z);
		PendingBlockData[Index] = BlockID;
		bHasPendingData = true;

		if (MetaRotation > 0)
		{
			BlockMetadata.Add(Index, MetaRotation);
		}
		else
		{
			BlockMetadata.Remove(Index);
		}
	}
}

void AChunkActor::AddFace(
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

void AChunkActor::GenerateMeshData(FChunkMeshData& OutSolidMeshData, FChunkMeshData& OutNonSolidMeshData) const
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
	// mesh keeps cave walls, cliff faces and deep stone out of it — otherwise a block of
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
	for (const uint8 ColumnTop : HeightMap)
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

void AChunkActor::AddTorchMesh(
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

void AChunkActor::UpdateTorchLights()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AChunkActor_UpdateTorchLights);

	// Release any lights previously acquired for this chunk back to the global pool.
	if (WorldGenerator.IsValid())
	{
		for (UPointLightComponent* Light : TorchLights)
		{
			WorldGenerator->ReleaseTorchLight(Light);
		}
	}
	TorchLights.Empty();

	struct FLightRequest
	{
		FVector Location = FVector::ZeroVector;
		bool bLamp = false;
		bool bBattery = false;
	};
	TArray<FLightRequest> Requests;

	AWorldGenerator* Generator = WorldGenerator.Get();
	for (const FVoxelLightSource& Source : LightSources)
	{
		const bool bTorch = Source.BlockID == static_cast<uint8>(EBlockType::Torch);
		const bool bLamp = Source.BlockID == static_cast<uint8>(EBlockType::Electric_Lamp);
		const bool bBattery = Source.BlockID == static_cast<uint8>(EBlockType::Battery);
		if (!bTorch && !bLamp && !bBattery)
		{
			continue;
		}

		// Lamps only emit while powered; batteries glow while they hold charge.
		if (bLamp && (!Generator || !Generator->IsLampPoweredAt(Source.Position)))
		{
			continue;
		}
		if (bBattery && (!Generator || Generator->GetBatteryChargeAt(Source.Position) <= 0.0f))
		{
			continue;
		}

		const int32 LocalX = Source.Position.X - ChunkCoord.X * CHUNK_SIZE_X;
		const int32 LocalY = Source.Position.Y - ChunkCoord.Y * CHUNK_SIZE_Y;
		const int32 LocalZ = Source.Position.Z;

		FLightRequest Request;
		Request.Location = GetActorLocation() + FVector(
			(static_cast<float>(LocalX) + 0.5f) * BlockScale,
			(static_cast<float>(LocalY) + 0.5f) * BlockScale,
			(static_cast<float>(LocalZ) + 0.65f) * BlockScale
		);
		Request.bLamp = bLamp;
		Request.bBattery = bBattery;
		Requests.Add(Request);
	}

	// Acquire from the global pool (max 16, shadowless). Stop once the pool is empty.
	if (Generator)
	{
		for (const FLightRequest& Request : Requests)
		{
			UPointLightComponent* Light = Generator->AcquireTorchLight();
			if (!Light)
			{
				break;
			}
			Light->SetWorldLocation(Request.Location);
			if (Request.bBattery)
			{
				// Charge indicator: a dim cyan halo above the battery while it holds charge.
				Light->SetWorldLocation(Request.Location + FVector(0.0f, 0.0f, BlockScale * 0.6f));
				Light->SetIntensity(1800.0f);
				Light->SetAttenuationRadius(650.0f);
				Light->SetLightColor(FLinearColor(0.35f, 0.75f, 1.0f));
			}
			else if (Request.bLamp)
			{
				// The lamp is a solid block: keep the light above its top face so the block
				// geometry cannot occlude the pool. Sodium, brighter and wider than a torch.
				Light->SetWorldLocation(Request.Location + FVector(0.0f, 0.0f, BlockScale * 0.45f));
				Light->SetIntensity(12000.0f);
				Light->SetAttenuationRadius(1600.0f);
				Light->SetLightColor(FLinearColor(1.0f, 0.72f, 0.35f));
			}
			else
			{
				Light->SetIntensity(2500.0f);
				Light->SetAttenuationRadius(900.0f);
				Light->SetLightColor(FLinearColor(1.0f, 0.78f, 0.50f));
			}
			TorchLights.Add(Light);
		}
	}

	bLightSourcesDirty = false;
}

void AChunkActor::RefreshLightSources()
{
	bLightSourcesDirty = true;
	UpdateTorchLights();
}

void AChunkActor::ClearTorchLights()
{
	if (WorldGenerator.IsValid())
	{
		for (UPointLightComponent* Light : TorchLights)
		{
			WorldGenerator->ReleaseTorchLight(Light);
		}
	}
	TorchLights.Empty();
}



void AChunkActor::ApplyMeshData(
	const FChunkMeshData& InSolidMeshData,
	const FChunkMeshData& InNonSolidMeshData,
	const FChunkMeshData& InCollisionMeshData)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AChunkActor_ApplyMeshData);

	// Render mesh: no collision. Chaos only sees the greedy CollisionMesh below.
	if (InSolidMeshData.IsEmpty())
	{
		if (ProceduralMesh)
		{
			ProceduralMesh->ClearMeshSection(0);
		}
	}
	else
	{
		FProcMeshSection* ExistingSolid = ProceduralMesh ? ProceduralMesh->GetProcMeshSection(0) : nullptr;
		const bool bCanUpdateSolid = ExistingSolid != nullptr
			&& ExistingSolid->ProcIndexBuffer.Num() == InSolidMeshData.Triangles.Num()
			&& FMemory::Memcmp(
				ExistingSolid->ProcIndexBuffer.GetData(),
				InSolidMeshData.Triangles.GetData(),
				static_cast<SIZE_T>(ExistingSolid->ProcIndexBuffer.Num()) * sizeof(int32)) == 0;

		if (bCanUpdateSolid)
		{
			ProceduralMesh->UpdateMeshSection_LinearColor(
				0,
				InSolidMeshData.Vertices,
				InSolidMeshData.Normals,
				InSolidMeshData.UV0,
				InSolidMeshData.UV1,
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				InSolidMeshData.VertexColors,
				InSolidMeshData.Tangents
			);
		}
		else if (ProceduralMesh)
		{
			ProceduralMesh->CreateMeshSection_LinearColor(
				0,
				InSolidMeshData.Vertices,
				InSolidMeshData.Triangles,
				InSolidMeshData.Normals,
				InSolidMeshData.UV0,
				InSolidMeshData.UV1,
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				InSolidMeshData.VertexColors,
				InSolidMeshData.Tangents,
				false, // no collision on the render mesh
				true   // sRGB conversion: the material decodes vertex color, keep weights linear
			);
		}

		UMaterialInterface* SolidMat = (WorldGenerator.IsValid() && WorldGenerator->TerrainMaterial)
			? WorldGenerator->TerrainMaterial
			: DefaultTerrainMaterial;

		if (SolidMat && ProceduralMesh)
		{
			ProceduralMesh->SetMaterial(0, SolidMat);
		}
	}

	// Collision mesh: greedy-merged solid faces, full physics. Sanitize defensively; the greedy
	// mesher never emits zero-area quads, but a malformed worker result must not reach Chaos.
	TArray<int32> SanitizedCollisionTriangles;
	int32 RemovedCollisionTriangles = 0;
	const bool bCollisionFiltered = SanitizeMeshTriangles(
		InCollisionMeshData.Vertices,
		InCollisionMeshData.Triangles,
		SanitizedCollisionTriangles,
		RemovedCollisionTriangles);
	const TArray<int32>& CollisionTriangles = bCollisionFiltered
		? SanitizedCollisionTriangles
		: InCollisionMeshData.Triangles;

	if (bCollisionFiltered)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ChunkActor (%d,%d): removed %d degenerate collision triangles before cooking."),
			ChunkCoord.X, ChunkCoord.Y, RemovedCollisionTriangles);
	}

	if (InCollisionMeshData.IsEmpty() || CollisionTriangles.Num() == 0)
	{
		if (CollisionMesh)
		{
			CollisionMesh->ClearMeshSection(0);
		}
	}
	else
	{
		FProcMeshSection* ExistingCollision = CollisionMesh ? CollisionMesh->GetProcMeshSection(0) : nullptr;
		const bool bCanUpdateCollision = ExistingCollision != nullptr
			&& ExistingCollision->ProcIndexBuffer.Num() == CollisionTriangles.Num()
			&& FMemory::Memcmp(
				ExistingCollision->ProcIndexBuffer.GetData(),
				CollisionTriangles.GetData(),
				static_cast<SIZE_T>(ExistingCollision->ProcIndexBuffer.Num()) * sizeof(int32)) == 0;

		if (bCanUpdateCollision)
		{
			CollisionMesh->UpdateMeshSection_LinearColor(
				0,
				InCollisionMeshData.Vertices,
				InCollisionMeshData.Normals,
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				TArray<FLinearColor>(),
				TArray<FProcMeshTangent>()
			);
		}
		else if (CollisionMesh)
		{
			// CreateMeshSection replaces the section and cooks the new trimesh in one step.
			CollisionMesh->CreateMeshSection_LinearColor(
				0,
				InCollisionMeshData.Vertices,
				CollisionTriangles,
				InCollisionMeshData.Normals,
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				TArray<FLinearColor>(),
				TArray<FProcMeshTangent>(),
				true, // generate collision
				false // no vertex colours, no sRGB conversion
			);
		}
	}

	// Section 0 on NonSolidMesh: Non-solid blocks (torches, seeds) — QueryOnly collision
	TArray<int32> SanitizedNonSolidTriangles;
	int32 RemovedNonSolidTriangles = 0;
	const bool bNonSolidFiltered = SanitizeMeshTriangles(
		InNonSolidMeshData.Vertices,
		InNonSolidMeshData.Triangles,
		SanitizedNonSolidTriangles,
		RemovedNonSolidTriangles);
	const TArray<int32>& NonSolidTriangles = bNonSolidFiltered
		? SanitizedNonSolidTriangles
		: InNonSolidMeshData.Triangles;

	if (bNonSolidFiltered)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ChunkActor (%d,%d): removed %d non-solid degenerate triangles before collision."),
			ChunkCoord.X, ChunkCoord.Y, RemovedNonSolidTriangles);
	}

	if (InNonSolidMeshData.IsEmpty())
	{
		if (NonSolidMesh)
		{
			NonSolidMesh->ClearMeshSection(0);
		}
	}
	else
	{
		FProcMeshSection* ExistingNonSolid = NonSolidMesh ? NonSolidMesh->GetProcMeshSection(0) : nullptr;
		const bool bCanUpdateNonSolid = ExistingNonSolid != nullptr
			&& ExistingNonSolid->ProcIndexBuffer.Num() == NonSolidTriangles.Num();

		if (bCanUpdateNonSolid)
		{
			NonSolidMesh->UpdateMeshSection_LinearColor(
				0,
				InNonSolidMeshData.Vertices,
				InNonSolidMeshData.Normals,
				InNonSolidMeshData.UV0,
				InNonSolidMeshData.UV1,
				TArray<FVector2D>(),
				TArray<FVector2D>(),
				InNonSolidMeshData.VertexColors,
				InNonSolidMeshData.Tangents
			);
		}
		else
		{
			if (NonSolidMesh)
			{
				NonSolidMesh->ClearMeshSection(0);
			}
			if (NonSolidMesh)
			{
				NonSolidMesh->CreateMeshSection_LinearColor(
					0,
					InNonSolidMeshData.Vertices,
					NonSolidTriangles,
					InNonSolidMeshData.Normals,
					InNonSolidMeshData.UV0,
					InNonSolidMeshData.UV1,
					TArray<FVector2D>(),
					TArray<FVector2D>(),
					InNonSolidMeshData.VertexColors,
					InNonSolidMeshData.Tangents,
					true, // Generate collision for trace queries
					true  // sRGB conversion: the material decodes vertex color, keep weights linear
				);
			}
		}

		UMaterialInterface* NonSolidMat = (WorldGenerator.IsValid() && WorldGenerator->TerrainMaterial)
			? WorldGenerator->TerrainMaterial
			: DefaultTerrainMaterial;

		if (NonSolidMat && NonSolidMesh)
		{
			NonSolidMesh->SetMaterial(0, NonSolidMat);
		}
	}

	if (bLightSourcesDirty)
	{
		UpdateTorchLights();
	}
}

void AChunkActor::ApplyPendingData()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AChunkActor_ApplyPendingData);

	if (!bHasPendingData || PendingBlockData.Num() == 0)
	{
		return;
	}

	const int32 TotalSize = CHUNK_SIZE_X * CHUNK_SIZE_Y * ChunkHeight;
	if (BlockData.Num() != TotalSize)
	{
		BlockData.SetNumZeroed(TotalSize);
	}

	FMemory::Memcpy(BlockData.GetData(), PendingBlockData.GetData(), TotalSize * sizeof(uint8));
	PendingBlockData.Reset();
	bHasPendingData = false;
	bHasGeneratedData = true;
	bLightSourcesDirty = true;
	++DataRevision;

	// Rebuild height map.
	for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
	{
		for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
		{
			uint8 TopZ = 0;
			for (int32 Z = ChunkHeight - 1; Z >= 0; --Z)
			{
				const uint8 BlockID = BlockData[GetBlockIndex(X, Y, Z)];
				if (BlockID != 0 && !FBlockHelpers::IsNonSolidBlock(BlockID))
				{
					TopZ = static_cast<uint8>(Z);
					break;
				}
			}
			HeightMap[Y * CHUNK_SIZE_X + X] = TopZ;
		}
	}
}

void AChunkActor::UpdateMesh()
{
	// Ensure pending generation data is applied before meshing.
	if (bHasPendingData)
	{
		ApplyPendingData();
	}

	FChunkMeshData SolidMeshData;
	FChunkMeshData NonSolidMeshData;
	FChunkMeshData CollisionMeshData;
	const FVoxelChunkSnapshot Snapshot = BuildMeshSnapshot();
	if (CVarSnapshotMesher.GetValueOnGameThread() != 0)
	{
		FVoxelMesher::Generate(Snapshot, SolidMeshData, NonSolidMeshData);
	}
	else
	{
		GenerateMeshData(SolidMeshData, NonSolidMeshData);
	}
	FVoxelCollisionMesher::Generate(Snapshot, CollisionMeshData);

	TArray<FVoxelLightSource> Sources;
	LamplighterLight::ExtractSources(Snapshot, Sources);
	SetLightSources(Sources);

	ApplyMeshData(SolidMeshData, NonSolidMeshData, CollisionMeshData);
}

void AChunkActor::SetMaterial(UMaterialInterface* Material)
{
	if (ProceduralMesh && Material)
	{
		ProceduralMesh->SetMaterial(0, Material);
	}
}

int32 AChunkActor::GetHitFaceAtLocation(const FVector& HitLocation) const
{
	// Project Face ID Convention (from AC_DestroySystem / BPI_BuildSystem):
	// Option 0 = Front (+X), Option 1 = Back (-X), Option 2 = Left (-Y), Option 3 = Right (+Y), Option 4 = Top (+Z), Option 5 = Bottom (-Z)

	// Determine incoming ray direction from player camera
	FVector RayDir = FVector::ZeroVector;
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && PC->PlayerCameraManager)
	{
		RayDir = (HitLocation - PC->PlayerCameraManager->GetCameraLocation()).GetSafeNormal();
	}

	// 6 face outward normals in world space
	static const FVector FaceNormals[6] = {
		FVector(1.0f, 0.0f, 0.0f),   // 0 = Front (+X)
		FVector(-1.0f, 0.0f, 0.0f),  // 1 = Back (-X)
		FVector(0.0f, -1.0f, 0.0f),  // 2 = Left (-Y)
		FVector(0.0f, 1.0f, 0.0f),   // 3 = Right (+Y)
		FVector(0.0f, 0.0f, 1.0f),   // 4 = Top (+Z)
		FVector(0.0f, 0.0f, -1.0f)   // 5 = Bottom (-Z)
	};

	if (!RayDir.IsNearlyZero())
	{
		// The face that was hit is the one whose outward normal directly opposes the incoming ray (-RayDir)
		const FVector InvRay = -RayDir;
		int32 BestFace = 4;
		float MaxDot = -2.0f;
		for (int32 i = 0; i < 6; ++i)
		{
			const float Dot = FVector::DotProduct(FaceNormals[i], InvRay);
			if (Dot > MaxDot)
			{
				MaxDot = Dot;
				BestFace = i;
			}
		}
		return BestFace;
	}

	// Geometric fallback if camera is unavailable
	const FVector LocalHit = HitLocation - GetActorLocation();
	const int32 X = FMath::Clamp(FMath::FloorToInt(LocalHit.X / BlockScale), 0, CHUNK_SIZE_X - 1);
	const int32 Y = FMath::Clamp(FMath::FloorToInt(LocalHit.Y / BlockScale), 0, CHUNK_SIZE_Y - 1);
	const int32 Z = FMath::Clamp(FMath::FloorToInt(LocalHit.Z / BlockScale), 0, ChunkHeight - 1);

	const FVector BlockCenter(
		(static_cast<float>(X) + 0.5f) * BlockScale,
		(static_cast<float>(Y) + 0.5f) * BlockScale,
		(static_cast<float>(Z) + 0.5f) * BlockScale
	);

	const FVector Delta = LocalHit - BlockCenter;
	const float AbsX = FMath::Abs(Delta.X);
	const float AbsY = FMath::Abs(Delta.Y);
	const float AbsZ = FMath::Abs(Delta.Z);

	if (AbsZ >= AbsX && AbsZ >= AbsY)
	{
		return (Delta.Z >= 0.0f) ? 4 : 5; // Top (4) : Bottom (5)
	}
	else if (AbsX >= AbsY)
	{
		return (Delta.X >= 0.0f) ? 0 : 1; // Front (+X = 0) : Back (-X = 1)
	}
	else
	{
		return (Delta.Y <= 0.0f) ? 2 : 3; // Left (-Y = 2) : Right (+Y = 3)
	}
}

bool AChunkActor::BreakBlockAtLocation(const FVector& HitLocation, uint8& OutBrokenBlockID)
{
	if (WorldGenerator.IsValid())
	{
		return WorldGenerator->BreakBlock(HitLocation, OutBrokenBlockID);
	}
	return false;
}

bool AChunkActor::GetBlockDataAtLocation(const FVector& HitLocation, uint8& OutBlockID, FVector& OutBlockCenter) const
{
	const FVector LocalHit = HitLocation - GetActorLocation();
	const int32 X = FMath::FloorToInt(LocalHit.X / BlockScale);
	const int32 Y = FMath::FloorToInt(LocalHit.Y / BlockScale);
	const int32 Z = FMath::FloorToInt(LocalHit.Z / BlockScale);

	if (!IsValidCoord(X, Y, Z))
	{
		OutBlockID = 0;
		return false;
	}

	OutBlockID = GetBlock(X, Y, Z);
	OutBlockCenter = GetActorLocation() + FVector(
		(static_cast<float>(X) + 0.5f) * BlockScale,
		(static_cast<float>(Y) + 0.5f) * BlockScale,
		(static_cast<float>(Z) + 0.5f) * BlockScale
	);
	return OutBlockID != 0;
}

uint8 AChunkActor::GetTargetedBlockID() const
{
	FIntVector TargetCoord = LastTargetedVoxelCoord;

	uint8 BlockID = 0;
	if (WorldGenerator.IsValid() && bHasTargetedVoxel)
	{
		WorldGenerator->GetVoxelAt(TargetCoord.X, TargetCoord.Y, TargetCoord.Z, BlockID);
	}

	// If not cached or pointing to Air, do a live raycast from the player's camera
	if (BlockID == 0 && WorldGenerator.IsValid())
	{
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			const FVector CamStart = PC->PlayerCameraManager->GetCameraLocation();
			const FVector CamEnd = CamStart + (PC->PlayerCameraManager->GetActorForwardVector() * (BlockScale * 6.0f));
			FHitResult Hit;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(PC->GetPawn());
			if (GetWorld()->LineTraceSingleByChannel(Hit, CamStart, CamEnd, ECC_WorldStatic, QParams))
			{
				const FVector SamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScale * 0.25f));
				int32 BX, BY, BZ;
				WorldGenerator->WorldLocationToVoxelCoord(SamplePos, BX, BY, BZ);
				TargetCoord = FIntVector(BX, BY, BZ);
				WorldGenerator->GetVoxelAt(TargetCoord.X, TargetCoord.Y, TargetCoord.Z, BlockID);
			}
		}
	}

	return BlockID;
}

FName AChunkActor::GetTargetedBlockRowName() const
{
	const uint8 BlockID = GetTargetedBlockID();
	if (BlockID == 0)
	{
		return NAME_None;
	}

	UDataTable* Table = WorldGenerator.IsValid() ? WorldGenerator->BlockDataTable : nullptr;
	if (!Table)
	{
		Table = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, TEXT("/Game/Data/Block_DataTable.Block_DataTable")));
	}

	if (Table)
	{
		const UScriptStruct* RowStruct = Table->GetRowStruct();
		for (auto It = Table->GetRowMap().CreateConstIterator(); It; ++It)
		{
			const uint8* RowData = It.Value();
			if (!RowData) continue;

			for (TFieldIterator<FIntProperty> PropIt(RowStruct); PropIt; ++PropIt)
			{
				if (PropIt->GetName().Contains(TEXT("BlockID"), ESearchCase::IgnoreCase))
				{
					if (PropIt->GetPropertyValue_InContainer(RowData) == static_cast<int32>(BlockID))
					{
						return It.Key(); // Matches Data Table Row Name, e.g. "Grass", "Dirt", "Stone"
					}
				}
			}
		}
	}

	return NAME_None;
}

void AChunkActor::BreakTargetedBlock()
{
	FIntVector TargetCoord = LastTargetedVoxelCoord;
	bool bHasTarget = bHasTargetedVoxel;

	uint8 BlockAtCoord = 0;
	if (WorldGenerator.IsValid() && bHasTarget)
	{
		WorldGenerator->GetVoxelAt(TargetCoord.X, TargetCoord.Y, TargetCoord.Z, BlockAtCoord);
		if (BlockAtCoord == 0)
		{
			// Cached voxel is gone (already broken or chunk remeshed): re-resolve it below.
			bHasTarget = false;
		}
	}

	// If not cached or pointing to Air, live raycast from camera
	if (!bHasTarget && WorldGenerator.IsValid())
	{
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			const FVector CamStart = PC->PlayerCameraManager->GetCameraLocation();
			const FVector CamEnd = CamStart + (PC->PlayerCameraManager->GetActorForwardVector() * (BlockScale * 6.0f));
			FHitResult Hit;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(PC->GetPawn());
			if (GetWorld()->LineTraceSingleByChannel(Hit, CamStart, CamEnd, ECC_WorldStatic, QParams))
			{
				const FVector SamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScale * 0.25f));
				int32 BX, BY, BZ;
				WorldGenerator->WorldLocationToVoxelCoord(SamplePos, BX, BY, BZ);
				TargetCoord = FIntVector(BX, BY, BZ);
				WorldGenerator->GetVoxelAt(TargetCoord.X, TargetCoord.Y, TargetCoord.Z, BlockAtCoord);
				bHasTarget = true;
			}
		}
	}

	if (WorldGenerator.IsValid() && bHasTarget && BlockAtCoord != 0 && BlockAtCoord != static_cast<uint8>(EBlockType::Bedrock))
	{
		uint8 DroppedID = 0;
		WorldGenerator->BreakBlockAtVoxel(TargetCoord.X, TargetCoord.Y, TargetCoord.Z, DroppedID);
		LastTargetedVoxelCoord = FIntVector(-1, -1, -1);
		bHasTargetedVoxel = false;
	}
}

float AChunkActor::GetTargetedBlockDurability() const
{
	const uint8 BlockID = GetTargetedBlockID();
	if (BlockID == 0)
	{
		return 0.5f;
	}

	UDataTable* Table = WorldGenerator.IsValid() ? WorldGenerator->BlockDataTable : nullptr;
	if (!Table)
	{
		Table = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, TEXT("/Game/Data/Block_DataTable.Block_DataTable")));
	}

	if (Table)
	{
		const UScriptStruct* RowStruct = Table->GetRowStruct();
		for (auto It = Table->GetRowMap().CreateConstIterator(); It; ++It)
		{
			const uint8* RowData = It.Value();
			if (!RowData) continue;

			int32 RowBlockID = -1;
			double RowDurability = 1.0;

			for (TFieldIterator<FProperty> PropIt(RowStruct); PropIt; ++PropIt)
			{
				FProperty* Prop = *PropIt;
				const FString PropName = Prop->GetName();
				if (PropName.Contains(TEXT("BlockID"), ESearchCase::IgnoreCase))
				{
					if (FIntProperty* IP = CastField<FIntProperty>(Prop))
						RowBlockID = IP->GetPropertyValue_InContainer(RowData);
				}
				else if (PropName.Contains(TEXT("Durability"), ESearchCase::IgnoreCase))
				{
					if (FDoubleProperty* DP = CastField<FDoubleProperty>(Prop))
						RowDurability = DP->GetPropertyValue_InContainer(RowData);
					else if (FFloatProperty* FP = CastField<FFloatProperty>(Prop))
						RowDurability = FP->GetPropertyValue_InContainer(RowData);
				}
			}

			if (RowBlockID == static_cast<int32>(BlockID))
			{
				return FMath::Max(0.05f, static_cast<float>(RowDurability));
			}
		}
	}

	return 1.0f;
}

float AChunkActor::GetHandMiningForce()
{
	return 1.0f;
}

float AChunkActor::GetCurrentBestToolMiningForce() const
{
	const uint8 BlockID = GetTargetedBlockID();

	// 1. Query player's BaublesSystem for equipped specialized tool
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && PC->GetPawn())
	{
		if (UBaublesSystem* Baubles = PC->GetPawn()->FindComponentByClass<UBaublesSystem>())
		{
			const float ToolForce = Baubles->GetBestMiningForce(BlockID);
			if (ToolForce > 1.0f)
			{
				return ToolForce;
			}
		}
	}

	// 2. Query WorldGenerator tier facade if applicable
	if (WorldGenerator.IsValid())
	{
		const float WorldGenForce = WorldGenerator->GetToolMiningForce();
		if (WorldGenForce > 1.0f)
		{
			return WorldGenForce;
		}
	}

	// 3. Fallback to base hand mining force
	return GetHandMiningForce();
}

float AChunkActor::GetTargetedBlockBreakTime(float MiningForce) const
{
	const float BestToolForce = GetCurrentBestToolMiningForce();

	// If a specific MiningForce > 1.0 was explicitly passed, respect it (or take higher of passed force or tool force).
	// If MiningForce <= 1.0 (e.g. 0.0 uninitialized or 1.0 default hand force from AC_DestroySystem), use the equipped tool force (which falls back to 1.0 Hand force if no tool equipped).
	float EffectiveMiningForce = BestToolForce;
	if (MiningForce > 1.0f)
	{
		EffectiveMiningForce = FMath::Max(MiningForce, BestToolForce);
	}

	const float Durability = GetTargetedBlockDurability();
	return UMiningQueueSystem::CalculateBreakTime(Durability, EffectiveMiningForce);
}

float AChunkActor::GetTargetedBlockPlayRate(float MiningForce, float TimelineLength) const
{
	const float BreakTime = GetTargetedBlockBreakTime(MiningForce);
	const float Len = FMath::Max(0.01f, TimelineLength);
	return Len / FMath::Max(0.01f, BreakTime);
}

UTexture2D* AChunkActor::GetBlockIconTexture(int32 InBlockID)
{
	// Crafted and powered blocks use their authored UI icon; natural blocks use the world texture.
	FName AuthoredIcon;
	switch (InBlockID)
	{
	case 15: AuthoredIcon = TEXT("crafting_table"); break;
	case 16: AuthoredIcon = TEXT("furnace"); break;
	case 28: AuthoredIcon = TEXT("generator"); break;
	case 29: AuthoredIcon = TEXT("electric_lamp"); break;
	case 30: AuthoredIcon = TEXT("battery"); break;
	case 31: AuthoredIcon = TEXT("cable"); break;
	default: break;
	}
	if (!AuthoredIcon.IsNone())
	{
		if (UTexture2D* Icon = LamplighterIcons::GetIcon(AuthoredIcon))
		{
			return Icon;
		}
	}

	// Texture path mappings must match EBlockType enum values exactly
	FString TextureName;
	switch (InBlockID)
	{
	case 1:  TextureName = TEXT("dirt"); break;                                   // Dirt
	case 2:  TextureName = TEXT("grass_block_side"); break;                       // Grass
	case 3:  TextureName = TEXT("cobblestone"); break;                             // Cobblestone
	case 4:  TextureName = TEXT("stone"); break;                                   // Stone
	case 5:  TextureName = TEXT("oak_log"); break;                                 // Wood Log
	case 6:  TextureName = TEXT("oak_planks"); break;                              // Wood Planks
	case 7:  TextureName = TEXT("iron_ore"); break;                                // Iron Ore
	case 8:  TextureName = TEXT("iron_block"); break;                              // Iron Block
	case 9:  TextureName = TEXT("gold_ore"); break;                                // Gold Ore
	case 10: TextureName = TEXT("gold_block"); break;                              // Gold Block
	case 11: TextureName = TEXT("diamond_ore"); break;                              // Diamond Ore
	case 12: TextureName = TEXT("diamond_block"); break;                          // Diamond Block
	case 13: TextureName = TEXT("emerald_ore"); break;                              // Emerald Ore
	case 14: TextureName = TEXT("emerald_block"); break;                          // Emerald Block
	case 15: TextureName = TEXT("crafting_table_front"); break;                    // Crafting Table
	case 16: TextureName = TEXT("furnace_front"); break;                           // Furnace
	case 17: TextureName = TEXT("oak_leaves"); break;                              // Leaves (mapped to oak_leaves in Patrix)
	case 18: TextureName = TEXT("sand"); break;                                    // Sand
	case 19: TextureName = TEXT("torch"); break;                                   // Torch
	case 20: TextureName = TEXT("barrel_side"); break;                             // Barrel
	case 21: TextureName = TEXT("glass"); break;                                   // Glass
	case 22: TextureName = TEXT("oak_planks"); break;                              // Fence
	case 23: TextureName = TEXT("oak_planks"); break;                              // Fence Door
	case 24: TextureName = TEXT("dark_oak_door_bottom"); break;                    // Door
	case 25: TextureName = TEXT("stone"); break;                                   // Bedrock
	case 26: TextureName = TEXT("glass"); break;                                   // Water
	case 27: TextureName = TEXT("coal_ore"); break;                                // Coal Ore
	case 28: TextureName = TEXT("furnace_front"); break;                           // Generator
	case 29: TextureName = TEXT("gold_block"); break;                              // Electric Lamp
	case 30: TextureName = TEXT("iron_block"); break;                              // Battery
	case 31: TextureName = TEXT("iron_block"); break;                              // Cable
	default:
		TextureName = TEXT("dirt");
		break;
	}

	// 1. Try high-res Patrix texture pack first
	const FString PatrixPath = FString::Printf(TEXT("/Game/Patrix_Texture_Pack/textures/block/%s.%s"), *TextureName, *TextureName);
	if (UTexture2D* PatrixTex = Cast<UTexture2D>(StaticLoadObject(UTexture2D::StaticClass(), nullptr, *PatrixPath)))
	{
		return PatrixTex;
	}

	// 2. Fallback to /Game/Textures/Blocks/
	const FString FallbackPath = FString::Printf(TEXT("/Game/Textures/Blocks/%s.%s"), *TextureName, *TextureName);
	return Cast<UTexture2D>(StaticLoadObject(UTexture2D::StaticClass(), nullptr, *FallbackPath));
}

UTexture2D* AChunkActor::GetBlockIconFromSlice(int32 TextureSliceIndex)
{
	static const TArray<FString> SliceTextureNames = {
		TEXT("barrel_bottom"),
		TEXT("barrel_side"),
		TEXT("barrel_top"),
		TEXT("barrel_top_open"),
		TEXT("coal_block"),
		TEXT("coal_ore"),
		TEXT("cobblestone"),
		TEXT("crafting_table_front"),
		TEXT("crafting_table_side"),
		TEXT("crafting_table_top"),
		TEXT("dark_oak_door_bottom"),
		TEXT("dark_oak_door_top"),
		TEXT("diamond_block"),
		TEXT("diamond_ore"),
		TEXT("dirt"),
		TEXT("emerald_block"),
		TEXT("emerald_ore"),
		TEXT("farmland"),
		TEXT("farmland_moist"),
		TEXT("furnace_front"),
		TEXT("furnace_front_on"),
		TEXT("furnace_side"),
		TEXT("furnace_top"),
		TEXT("glass"),
		TEXT("gold_block"),
		TEXT("gold_ore"),
		TEXT("grass_block_side"),
		TEXT("grass_block_top"),
		TEXT("iron_block"),
		TEXT("iron_ore"),
		TEXT("oak_leaves"), // mapped from leaves for Patrix pack
		TEXT("oak_log"),
		TEXT("oak_log_top"),
		TEXT("oak_planks"),
		TEXT("sand"),
		TEXT("stone"),
		TEXT("torch")
	};

	FString Name = TEXT("dirt");
	if (SliceTextureNames.IsValidIndex(TextureSliceIndex))
	{
		Name = SliceTextureNames[TextureSliceIndex];
	}

	// 1. Try high-res Patrix texture pack first
	const FString PatrixPath = FString::Printf(TEXT("/Game/Patrix_Texture_Pack/textures/block/%s.%s"), *Name, *Name);
	if (UTexture2D* PatrixTex = Cast<UTexture2D>(StaticLoadObject(UTexture2D::StaticClass(), nullptr, *PatrixPath)))
	{
		return PatrixTex;
	}

	// 2. Fallback to /Game/Textures/Blocks/
	const FString FallbackPath = FString::Printf(TEXT("/Game/Textures/Blocks/%s.%s"), *Name, *Name);
	return Cast<UTexture2D>(StaticLoadObject(UTexture2D::StaticClass(), nullptr, *FallbackPath));
}

uint8 AChunkActor::GetGlobalTargetedBlockID(UObject* WorldContextObject, APlayerController* PlayerController)
{
	if (!PlayerController || !PlayerController->PlayerCameraManager)
	{
		return 0;
	}

	UWorld* World = nullptr;
	if (WorldContextObject)
	{
		World = WorldContextObject->GetWorld();
	}
	if (!World && PlayerController)
	{
		World = PlayerController->GetWorld();
	}
	if (!World) return 0;

	const FVector CamStart = PlayerController->PlayerCameraManager->GetCameraLocation();
	const FVector CamEnd = CamStart + (PlayerController->PlayerCameraManager->GetActorForwardVector() * 1000.0f);

	FHitResult Hit;
	FCollisionQueryParams QParams;
	QParams.AddIgnoredActor(PlayerController->GetPawn());

	if (World->LineTraceSingleByChannel(Hit, CamStart, CamEnd, ECC_WorldStatic, QParams))
	{
		if (AChunkActor* HitChunk = Cast<AChunkActor>(Hit.GetActor()))
		{
			if (HitChunk->WorldGenerator.IsValid())
			{
				AWorldGenerator* WorldGen = HitChunk->WorldGenerator.Get();
				const float BlockScaleVal = HitChunk->BlockScale;

				const FVector SamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScaleVal * 0.25f));
				int32 BX, BY, BZ;
				WorldGen->WorldLocationToVoxelCoord(SamplePos, BX, BY, BZ);

				uint8 BlockID = 0;
				WorldGen->GetVoxelAt(BX, BY, BZ, BlockID);
				return BlockID;
			}
		}
	}

	return 0;
}

FIntVector AChunkActor::GetGlobalTargetedBlockVoxel(UObject* WorldContextObject, APlayerController* PlayerController)
{
	if (!PlayerController || !PlayerController->PlayerCameraManager)
	{
		return FIntVector(-1, -1, -1);
	}

	UWorld* World = nullptr;
	if (WorldContextObject)
	{
		World = WorldContextObject->GetWorld();
	}
	if (!World && PlayerController)
	{
		World = PlayerController->GetWorld();
	}
	if (!World)
	{
		return FIntVector(-1, -1, -1);
	}

	const FVector CamStart = PlayerController->PlayerCameraManager->GetCameraLocation();
	const FVector CamEnd = CamStart + (PlayerController->PlayerCameraManager->GetActorForwardVector() * 1000.0f);

	FHitResult Hit;
	FCollisionQueryParams QParams;
	QParams.AddIgnoredActor(PlayerController->GetPawn());

	if (World->LineTraceSingleByChannel(Hit, CamStart, CamEnd, ECC_WorldStatic, QParams))
	{
		if (AChunkActor* HitChunk = Cast<AChunkActor>(Hit.GetActor()))
		{
			if (HitChunk->WorldGenerator.IsValid())
			{
				AWorldGenerator* WorldGen = HitChunk->WorldGenerator.Get();
				const float BlockScaleVal = HitChunk->BlockScale;

				// Recul léger vers l'intérieur du bloc visé
				const FVector SamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScaleVal * 0.25f));

				int32 BX, BY, BZ;
				WorldGen->WorldLocationToVoxelCoord(SamplePos, BX, BY, BZ);

				return FIntVector(BX, BY, BZ);
			}
		}
	}

	return FIntVector(-1, -1, -1);
}