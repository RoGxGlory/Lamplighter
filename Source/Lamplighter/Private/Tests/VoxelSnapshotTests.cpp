// LAMPLIGHTER - immutable voxel snapshots and stale-result rejection (VOX-03a).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ChunkActor.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"
#include "VoxelDataTypes.h"
#include "World/VoxelChunkSnapshot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoxelSnapshotRevisionTest,
	"Lamplighter.Voxel.SnapshotRevision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVoxelSnapshotRevisionTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the voxel snapshot test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	AChunkActor* Source = World ? World->SpawnActor<AChunkActor>() : nullptr;
	AChunkActor* Target = World ? World->SpawnActor<AChunkActor>() : nullptr;
	TestNotNull(TEXT("source chunk spawned"), Source);
	TestNotNull(TEXT("target chunk spawned"), Target);
	if (!Source || !Target)
	{
		return false;
	}

	Source->InitializeChunk(FChunkCoord(0, 0), 32, 100.0f, nullptr);
	Target->InitializeChunk(FChunkCoord(0, 0), 32, 100.0f, nullptr);

	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);
	Source->SetBlock(1, 1, 5, Stone);
	TestEqual(TEXT("one write advances the revision"), Source->GetDataRevision(), 1);

	const FVoxelChunkSnapshot Snapshot = Source->CaptureSnapshot();
	TestTrue(TEXT("snapshot is valid"), Snapshot.IsValid());
	TestEqual(TEXT("snapshot captures the revision"), Snapshot.DataRevision, 1);
	TestEqual(TEXT("snapshot sees the block"), Snapshot.GetBlock(1, 1, 5), Stone);
	TestEqual(TEXT("snapshot sees the height"), static_cast<int32>(Snapshot.HeightMap[1 * CHUNK_SIZE_X + 1]), 5);

	// The snapshot is immutable: later writes must not leak into it.
	Source->SetBlock(1, 1, 6, Stone);
	TestEqual(TEXT("later write does not alter the snapshot"), Snapshot.GetBlock(1, 1, 6), 0);
	TestEqual(TEXT("source revision moved on"), Source->GetDataRevision(), 2);

	TestTrue(TEXT("snapshot applies to a fresh chunk"), Target->ApplySnapshot(Snapshot));
	TestEqual(TEXT("applied block"), Target->GetBlock(1, 1, 5), Stone);
	TestEqual(TEXT("applied height"), Target->GetHeightAt(1, 1), 5);
	TestEqual(TEXT("applied revision"), Target->GetDataRevision(), 1);

	// A chunk that already has newer data must reject the older snapshot.
	Target->SetBlock(2, 2, 4, Stone);
	TestEqual(TEXT("target revision advanced"), Target->GetDataRevision(), 2);
	TestFalse(TEXT("stale snapshot is rejected"), Target->ApplySnapshot(Snapshot));
	TestEqual(TEXT("stale apply leaves the revision untouched"), Target->GetDataRevision(), 2);
	TestEqual(TEXT("stale apply leaves the newer block untouched"), Target->GetBlock(2, 2, 4), Stone);

	// Generated data publishes through ApplyPendingData and advances the revision too.
	Target->SetBlockGenerated(3, 3, 7, Stone);
	const int32 BeforePending = Target->GetDataRevision();
	Target->ApplyPendingData();
	TestTrue(TEXT("generated apply advances the revision"), Target->GetDataRevision() > BeforePending);
	TestEqual(TEXT("generated block is published"), Target->GetBlock(3, 3, 7), Stone);

	FVoxelChunkSnapshot WrongCoord = Snapshot;
	WrongCoord.Coord = FChunkCoord(9, 9);
	TestFalse(TEXT("a snapshot from another chunk is rejected"), Target->ApplySnapshot(WrongCoord));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
