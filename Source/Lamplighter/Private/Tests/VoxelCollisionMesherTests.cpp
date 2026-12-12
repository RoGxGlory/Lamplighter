// LAMPLIGHTER - greedy collision mesher tests (VOX-04b).
//
// The collision mesh must cover exactly the exposed solid faces, merged into fewer, larger
// quads. The area test is the invariant: summing the merged triangle areas must equal the
// brute-force exposed face area of the same snapshot.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VoxelDataTypes.h"
#include "World/VoxelChunkSnapshot.h"
#include "World/VoxelCollisionMesher.h"

namespace
{
	constexpr int32 TestHeight = 48;
	constexpr float TestScale = 100.0f;

	FVoxelChunkSnapshot MakeFlatSnapshot()
	{
		FVoxelChunkSnapshot Snapshot;
		Snapshot.Coord = FChunkCoord(0, 0);
		Snapshot.Height = TestHeight;
		Snapshot.BlockScale = TestScale;
		Snapshot.Blocks.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y * TestHeight);
		Snapshot.HeightMap.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y);
		Snapshot.PaddedBlocks.SetNumZeroed(
			FVoxelChunkSnapshot::PaddedWidth * FVoxelChunkSnapshot::PaddedWidth * TestHeight);
		return Snapshot;
	}

	void SetBlock(FVoxelChunkSnapshot& Snapshot, const int32 X, const int32 Y, const int32 Z, const uint8 BlockID)
	{
		Snapshot.Blocks[X + Y * CHUNK_SIZE_X + Z * CHUNK_SIZE_X * CHUNK_SIZE_Y] = BlockID;
		Snapshot.PaddedBlocks[Snapshot.GetPaddedIndex(X, Y, Z)] = BlockID;
		if (BlockID != 0)
		{
			const int32 Column = X + Y * CHUNK_SIZE_X;
			Snapshot.HeightMap[Column] = static_cast<uint8>(FMath::Max<int32>(Snapshot.HeightMap[Column], Z));
		}
	}

	bool IsSolid(const uint8 BlockID)
	{
		return BlockID != 0 && !FBlockHelpers::IsNonSolidBlock(BlockID);
	}

	float SumTriangleArea(const FChunkMeshData& MeshData)
	{
		double Area = 0.0;
		for (int32 Index = 0; Index + 2 < MeshData.Triangles.Num(); Index += 3)
		{
			const FVector A = MeshData.Vertices[MeshData.Triangles[Index + 0]];
			const FVector B = MeshData.Vertices[MeshData.Triangles[Index + 1]];
			const FVector C = MeshData.Vertices[MeshData.Triangles[Index + 2]];
			Area += 0.5 * FVector::CrossProduct(B - A, C - A).Size();
		}
		return static_cast<float>(Area);
	}

	float ExposedFaceArea(const FVoxelChunkSnapshot& Snapshot)
	{
		const int32 Directions[6][3] = {
			{ +1, 0, 0 }, { -1, 0, 0 },
			{ 0, +1, 0 }, { 0, -1, 0 },
			{ 0, 0, +1 }, { 0, 0, -1 },
		};

		int32 FaceCount = 0;
		for (int32 Z = 0; Z < Snapshot.Height; ++Z)
		{
			for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
			{
				for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
				{
					if (!IsSolid(Snapshot.GetPaddedBlock(X, Y, Z)))
					{
						continue;
					}
					for (const auto& Direction : Directions)
					{
						if (!IsSolid(Snapshot.GetPaddedBlock(
							X + Direction[0], Y + Direction[1], Z + Direction[2])))
						{
							++FaceCount;
						}
					}
				}
			}
		}

		return FaceCount * Snapshot.BlockScale * Snapshot.BlockScale;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCollisionMesherFlatSlabTest,
	"Lamplighter.Voxel.CollisionMesherFlatSlab",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCollisionMesherFlatSlabTest::RunTest(const FString& Parameters)
{
	FVoxelChunkSnapshot Snapshot = MakeFlatSnapshot();
	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);
	for (int32 Z = 4; Z <= 7; ++Z)
	{
		for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
		{
			for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
			{
				SetBlock(Snapshot, X, Y, Z, Stone);
			}
		}
	}

	FChunkMeshData Collision;
	FVoxelCollisionMesher::Generate(Snapshot, Collision);

	// A full 16x16x4 slab is six rectangles: top, bottom and four sides.
	TestEqual(TEXT("flat slab vertex count"), Collision.Vertices.Num(), 24);
	TestEqual(TEXT("flat slab index count"), Collision.Triangles.Num(), 36);

	const float ExpectedArea = ExposedFaceArea(Snapshot);
	TestTrue(TEXT("flat slab covers the exposed surface"),
		FMath::IsNearlyEqual(SumTriangleArea(Collision), ExpectedArea, 1.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCollisionMesherCoversExposedFacesTest,
	"Lamplighter.Voxel.CollisionMesherCoversExposedFaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCollisionMesherCoversExposedFacesTest::RunTest(const FString& Parameters)
{
	FVoxelChunkSnapshot Snapshot = MakeFlatSnapshot();
	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);

	// Deterministic stepped terrain with caves: the merged mesh must cover exactly the same
	// area as the brute-force exposed face set, no matter how the rectangles are laid out.
	for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
	{
		for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
		{
			const int32 Surface = 6 + ((X * 7 + Y * 13) % 9);
			for (int32 Z = 0; Z <= Surface; ++Z)
			{
				if (Z == 3 && ((X + Y) % 4 == 0))
				{
					continue; // small cave pocket
				}
				SetBlock(Snapshot, X, Y, Z, Stone);
			}
		}
	}

	FChunkMeshData Collision;
	FVoxelCollisionMesher::Generate(Snapshot, Collision);

	TestTrue(TEXT("stepped terrain produces collision geometry"), Collision.Vertices.Num() > 0);
	TestEqual(TEXT("every quad contributes four vertices"), Collision.Vertices.Num() % 4, 0);

	const float ExpectedArea = ExposedFaceArea(Snapshot);
	const float ActualArea = SumTriangleArea(Collision);
	TestTrue(TEXT("merged collision covers the exact exposed area"),
		FMath::IsNearlyEqual(ActualArea, ExpectedArea, 1.0f));

	bool bNoDegenerate = true;
	for (int32 Index = 0; Index + 2 < Collision.Triangles.Num(); Index += 3)
	{
		const FVector A = Collision.Vertices[Collision.Triangles[Index + 0]];
		const FVector B = Collision.Vertices[Collision.Triangles[Index + 1]];
		const FVector C = Collision.Vertices[Collision.Triangles[Index + 2]];
		if (FVector::CrossProduct(B - A, C - A).SizeSquared() <= 1.0e-4f)
		{
			bNoDegenerate = false;
			break;
		}
	}
	TestTrue(TEXT("no degenerate collision triangle"), bNoDegenerate);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
