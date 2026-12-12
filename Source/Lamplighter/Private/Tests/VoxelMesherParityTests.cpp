// LAMPLIGHTER - parity between the legacy actor mesher and the pure snapshot mesher.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ChunkActor.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"
#include "VoxelDataTypes.h"
#include "World/VoxelMesher.h"

namespace
{
	void CompareMesh(FAutomationTestBase& Test, const TCHAR* Label, const FChunkMeshData& A, const FChunkMeshData& B)
	{
		Test.TestEqual(FString::Printf(TEXT("%s vertices"), Label), A.Vertices.Num(), B.Vertices.Num());
		Test.TestEqual(FString::Printf(TEXT("%s triangles"), Label), A.Triangles.Num(), B.Triangles.Num());
		Test.TestEqual(FString::Printf(TEXT("%s normals"), Label), A.Normals.Num(), B.Normals.Num());
		Test.TestEqual(FString::Printf(TEXT("%s uv0"), Label), A.UV0.Num(), B.UV0.Num());
		Test.TestEqual(FString::Printf(TEXT("%s uv1"), Label), A.UV1.Num(), B.UV1.Num());
		Test.TestEqual(FString::Printf(TEXT("%s colors"), Label), A.VertexColors.Num(), B.VertexColors.Num());
		Test.TestEqual(FString::Printf(TEXT("%s tangents"), Label), A.Tangents.Num(), B.Tangents.Num());

		const int32 Count = FMath::Min(A.Vertices.Num(), B.Vertices.Num());
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!A.Vertices[Index].Equals(B.Vertices[Index], 0.001f))
			{
				Test.AddError(FString::Printf(TEXT("%s vertex %d differs"), Label, Index));
				break;
			}
			if (!A.UV0[Index].Equals(B.UV0[Index], 0.001f)
				|| !A.UV1[Index].Equals(B.UV1[Index], 0.001f)
				|| !A.VertexColors[Index].Equals(B.VertexColors[Index], 0.001f))
			{
				Test.AddError(FString::Printf(TEXT("%s attributes %d differ"), Label, Index));
				break;
			}
		}

		const int32 TriangleCount = FMath::Min(A.Triangles.Num(), B.Triangles.Num());
		for (int32 Index = 0; Index < TriangleCount; ++Index)
		{
			if (A.Triangles[Index] != B.Triangles[Index])
			{
				Test.AddError(FString::Printf(TEXT("%s triangle %d differs"), Label, Index));
				break;
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoxelMesherParityTest,
	"Lamplighter.Voxel.MesherParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVoxelMesherParityTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the mesher parity test world"));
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
	Chunk->InitializeChunk(FChunkCoord(0, 0), 32, 100.0f, nullptr);

	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);
	const uint8 Grass = static_cast<uint8>(EBlockType::Grass);
	const uint8 Glass = static_cast<uint8>(EBlockType::Glass);
	const uint8 Leaves = static_cast<uint8>(EBlockType::Leaves);
	const uint8 Torch = static_cast<uint8>(EBlockType::Torch);

	for (int32 X = 2; X < 13; ++X)
	{
		for (int32 Y = 2; Y < 13; ++Y)
		{
			Chunk->SetBlock(X, Y, 4, Stone);
			Chunk->SetBlock(X, Y, 5, (X + Y) % 3 == 0 ? Grass : Stone);
		}
	}
	Chunk->SetBlock(4, 4, 6, Glass);
	Chunk->SetBlock(5, 5, 6, Leaves);
	Chunk->SetBlock(6, 6, 6, Torch);
	Chunk->SetBlock(7, 7, 6, Stone);

	FChunkMeshData OldSolid;
	FChunkMeshData OldNonSolid;
	Chunk->GenerateMeshData(OldSolid, OldNonSolid);

	const FVoxelChunkSnapshot Snapshot = Chunk->BuildMeshSnapshot();
	TestTrue(TEXT("mesh snapshot is valid"), Snapshot.IsValid());
	TestFalse(TEXT("no world tables without a generator"), Snapshot.bHasWorldTables);

	FChunkMeshData NewSolid;
	FChunkMeshData NewNonSolid;
	FVoxelMesher::Generate(Snapshot, NewSolid, NewNonSolid);

	CompareMesh(*this, TEXT("solid"), OldSolid, NewSolid);
	CompareMesh(*this, TEXT("non-solid"), OldNonSolid, NewNonSolid);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
