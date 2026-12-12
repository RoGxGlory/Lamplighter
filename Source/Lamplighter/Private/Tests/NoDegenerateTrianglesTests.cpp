// LAMPLIGHTER - collision-mesh hygiene: the procedural mesher must never emit degenerate
// triangles. Chaos logs one warning per degenerate triangle during every collision cook.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ChunkActor.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"
#include "VoxelDataTypes.h"
#include "World/VoxelChunkSnapshot.h"
#include "World/VoxelMesher.h"

namespace
{
	bool FindDegenerateTriangle(
		const FChunkMeshData& MeshData,
		const TCHAR* Label,
		FAutomationTestBase& Test)
	{
		for (int32 Index = 0; Index + 2 < MeshData.Triangles.Num(); Index += 3)
		{
			const int32 I0 = MeshData.Triangles[Index + 0];
			const int32 I1 = MeshData.Triangles[Index + 1];
			const int32 I2 = MeshData.Triangles[Index + 2];
			if (!MeshData.Vertices.IsValidIndex(I0)
				|| !MeshData.Vertices.IsValidIndex(I1)
				|| !MeshData.Vertices.IsValidIndex(I2))
			{
				Test.AddError(FString::Printf(TEXT("%s: triangle %d has an invalid index"), Label, Index / 3));
				return true;
			}

			const FVector A = MeshData.Vertices[I0];
			const FVector B = MeshData.Vertices[I1];
			const FVector C = MeshData.Vertices[I2];
			if (FVector::CrossProduct(B - A, C - A).SizeSquared() <= 1.0e-4f)
			{
				Test.AddError(FString::Printf(
					TEXT("%s: degenerate triangle %d at (%.1f %.1f %.1f), (%.1f %.1f %.1f), (%.1f %.1f %.1f)"),
					Label,
					Index / 3,
					A.X, A.Y, A.Z,
					B.X, B.Y, B.Z,
					C.X, C.Y, C.Z));
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNoDegenerateTrianglesTest,
	"Lamplighter.Voxel.NoDegenerateTriangles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNoDegenerateTrianglesTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the degenerate-triangle test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	AChunkActor* Chunk = World ? World->SpawnActor<AChunkActor>() : nullptr;
	TestNotNull(TEXT("chunk spawned"), Chunk);
	if (!Chunk)
	{
		return false;
	}
	Chunk->InitializeChunk(FChunkCoord(0, 0), 48, 100.0f, nullptr);

	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);
	const uint8 Grass = static_cast<uint8>(EBlockType::Grass);
	const uint8 Sand = static_cast<uint8>(EBlockType::Sand);
	const uint8 Leaves = static_cast<uint8>(EBlockType::Leaves);
	const uint8 Glass = static_cast<uint8>(EBlockType::Glass);
	const uint8 Torch = static_cast<uint8>(EBlockType::Torch);
	const uint8 Water = static_cast<uint8>(EBlockType::Water);

	for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
	{
		for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
		{
			Chunk->SetBlock(X, Y, 3, Stone);
			Chunk->SetBlock(X, Y, 4, (X + Y) % 4 == 0 ? Sand : ((X * Y) % 3 == 0 ? Grass : Stone));
		}
	}
	for (int32 Index = 0; Index < 12; ++Index)
	{
		Chunk->SetBlock(2 + Index, 2, 5, Torch);
		Chunk->SetBlock(2 + Index, 13, 5, Leaves);
		Chunk->SetBlock(2 + Index, 10, 5, Glass);
	}
	Chunk->SetBlock(8, 8, 4, Water);
	Chunk->SetBlock(9, 9, 4, Torch);

	FChunkMeshData LegacySolid;
	FChunkMeshData LegacyNonSolid;
	Chunk->GenerateMeshData(LegacySolid, LegacyNonSolid);
	TestFalse(TEXT("legacy solid mesh has no degenerate triangle"),
		FindDegenerateTriangle(LegacySolid, TEXT("legacy solid"), *this));
	TestFalse(TEXT("legacy non-solid mesh has no degenerate triangle"),
		FindDegenerateTriangle(LegacyNonSolid, TEXT("legacy non-solid"), *this));

	const FVoxelChunkSnapshot Snapshot = Chunk->BuildMeshSnapshot();
	TestTrue(TEXT("snapshot is valid"), Snapshot.IsValid());
	FChunkMeshData SnapshotSolid;
	FChunkMeshData SnapshotNonSolid;
	FVoxelMesher::Generate(Snapshot, SnapshotSolid, SnapshotNonSolid);
	TestFalse(TEXT("snapshot solid mesh has no degenerate triangle"),
		FindDegenerateTriangle(SnapshotSolid, TEXT("snapshot solid"), *this));
	TestFalse(TEXT("snapshot non-solid mesh has no degenerate triangle"),
		FindDegenerateTriangle(SnapshotNonSolid, TEXT("snapshot non-solid"), *this));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
