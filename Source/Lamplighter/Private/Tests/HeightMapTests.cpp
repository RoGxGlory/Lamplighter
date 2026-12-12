// LAMPLIGHTER - chunk heightmap maintenance tests (VOX-02).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ChunkActor.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"
#include "VoxelDataTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FHeightMapTest,
	"Lamplighter.Voxel.HeightMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeightMapTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the heightmap test world"));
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
	const uint8 Torch = static_cast<uint8>(EBlockType::Torch);
	const uint8 Air = static_cast<uint8>(EBlockType::Air);

	TestEqual(TEXT("empty column starts at zero"), Chunk->GetHeightAt(1, 1), 0);

	Chunk->SetBlock(1, 1, 10, Stone);
	TestEqual(TEXT("placing stone raises the height"), Chunk->GetHeightAt(1, 1), 10);

	Chunk->SetBlock(1, 1, 12, Torch);
	TestEqual(TEXT("a non-solid torch does not raise the height"), Chunk->GetHeightAt(1, 1), 10);

	Chunk->SetBlock(1, 1, 8, Stone);
	TestEqual(TEXT("placing below the top does not change the height"), Chunk->GetHeightAt(1, 1), 10);

	Chunk->SetBlock(1, 1, 10, Air);
	TestEqual(TEXT("removing the top scans down to the next solid"), Chunk->GetHeightAt(1, 1), 8);

	Chunk->SetBlock(1, 1, 8, Air);
	TestEqual(TEXT("removing the last solid returns to zero"), Chunk->GetHeightAt(1, 1), 0);

	Chunk->SetBlockWithMeta(2, 2, 6, Stone, 1);
	TestEqual(TEXT("metadata writes maintain the height"), Chunk->GetHeightAt(2, 2), 6);
	Chunk->SetBlockWithMeta(2, 2, 6, Air, 0);
	TestEqual(TEXT("metadata removals maintain the height"), Chunk->GetHeightAt(2, 2), 0);

	TestEqual(TEXT("invalid columns return -1"), Chunk->GetHeightAt(-1, 0), -1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
