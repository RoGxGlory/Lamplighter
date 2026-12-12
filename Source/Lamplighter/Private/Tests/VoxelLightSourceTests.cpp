// LAMPLIGHTER - worker-extracted light source tests (VOX-04c).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ChunkActor.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"
#include "VoxelDataTypes.h"
#include "World/VoxelChunkSnapshot.h"
#include "World/VoxelLightSources.h"

namespace
{
	constexpr int32 LightTestHeight = 48;

	FVoxelChunkSnapshot MakeLightSnapshot(const FChunkCoord Coord)
	{
		FVoxelChunkSnapshot Snapshot;
		Snapshot.Coord = Coord;
		Snapshot.Height = LightTestHeight;
		Snapshot.BlockScale = 100.0f;
		Snapshot.Blocks.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y * LightTestHeight);
		Snapshot.HeightMap.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y);
		Snapshot.PaddedBlocks.SetNumZeroed(
			FVoxelChunkSnapshot::PaddedWidth * FVoxelChunkSnapshot::PaddedWidth * LightTestHeight);
		return Snapshot;
	}

	void SetSnapshotBlock(
		FVoxelChunkSnapshot& Snapshot,
		const int32 X,
		const int32 Y,
		const int32 Z,
		const uint8 BlockID)
	{
		Snapshot.Blocks[X + Y * CHUNK_SIZE_X + Z * CHUNK_SIZE_X * CHUNK_SIZE_Y] = BlockID;
		Snapshot.PaddedBlocks[Snapshot.GetPaddedIndex(X, Y, Z)] = BlockID;
		if (BlockID != 0)
		{
			const int32 Column = X + Y * CHUNK_SIZE_X;
			Snapshot.HeightMap[Column] = static_cast<uint8>(
				FMath::Max<int32>(Snapshot.HeightMap[Column], Z));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLightSourceExtractionTest,
	"Lamplighter.Light.SourceExtraction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLightSourceExtractionTest::RunTest(const FString& Parameters)
{
	FVoxelChunkSnapshot Snapshot = MakeLightSnapshot(FChunkCoord(2, -3));
	SetSnapshotBlock(Snapshot, 2, 3, 5, static_cast<uint8>(EBlockType::Torch));
	SetSnapshotBlock(Snapshot, 10, 11, 6, static_cast<uint8>(EBlockType::Electric_Lamp));
	SetSnapshotBlock(Snapshot, 12, 12, 7, static_cast<uint8>(EBlockType::Battery));
	SetSnapshotBlock(Snapshot, 4, 4, 4, static_cast<uint8>(EBlockType::Stone));

	TArray<FVoxelLightSource> Sources;
	LamplighterLight::ExtractSources(Snapshot, Sources);

	TestEqual(TEXT("three light sources"), Sources.Num(), 3);
	if (Sources.Num() == 3)
	{
		TestEqual(TEXT("torch world x"), Sources[0].Position.X, 2 * CHUNK_SIZE_X + 2);
		TestEqual(TEXT("torch world y"), Sources[0].Position.Y, -3 * CHUNK_SIZE_Y + 3);
		TestEqual(TEXT("torch z"), Sources[0].Position.Z, 5);
		TestEqual(TEXT("torch id"), static_cast<int32>(Sources[0].BlockID),
			static_cast<int32>(EBlockType::Torch));

		TestEqual(TEXT("lamp world x"), Sources[1].Position.X, 2 * CHUNK_SIZE_X + 10);
		TestEqual(TEXT("lamp world y"), Sources[1].Position.Y, -3 * CHUNK_SIZE_Y + 11);
		TestEqual(TEXT("lamp z"), Sources[1].Position.Z, 6);
		TestEqual(TEXT("lamp id"), static_cast<int32>(Sources[1].BlockID),
			static_cast<int32>(EBlockType::Electric_Lamp));

		TestEqual(TEXT("battery world x"), Sources[2].Position.X, 2 * CHUNK_SIZE_X + 12);
		TestEqual(TEXT("battery world y"), Sources[2].Position.Y, -3 * CHUNK_SIZE_Y + 12);
		TestEqual(TEXT("battery z"), Sources[2].Position.Z, 7);
		TestEqual(TEXT("battery id"), static_cast<int32>(Sources[2].BlockID),
			static_cast<int32>(EBlockType::Battery));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLightSkyExposureTest,
	"Lamplighter.Light.SkyExposure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLightSkyExposureTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the sky exposure test world"));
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
	Chunk->InitializeChunk(FChunkCoord(0, 0), LightTestHeight, 100.0f, nullptr);

	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);
	const uint8 Air = static_cast<uint8>(EBlockType::Air);
	const uint8 Torch = static_cast<uint8>(EBlockType::Torch);

	Chunk->SetBlock(5, 5, 10, Stone);
	TestFalse(TEXT("voxel under a roof is not sky-exposed"),
		Chunk->IsSkyExposedAbove(5, 5, 9));
	TestTrue(TEXT("voxel in an open column is sky-exposed"),
		Chunk->IsSkyExposedAbove(6, 5, 9));

	Chunk->SetBlock(5, 5, 10, Air);
	TestTrue(TEXT("removing the roof opens the shaft"),
		Chunk->IsSkyExposedAbove(5, 5, 9));

	Chunk->SetBlock(5, 5, 10, Torch);
	TestTrue(TEXT("a non-solid torch does not block the sky"),
		Chunk->IsSkyExposedAbove(5, 5, 9));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLightCachedSourceQueryTest,
	"Lamplighter.Light.CachedSourceQuery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLightCachedSourceQueryTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the cached source test world"));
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
	Chunk->InitializeChunk(FChunkCoord(2, -3), LightTestHeight, 100.0f, nullptr);

	TArray<FVoxelLightSource> Sources;
	FVoxelLightSource Torch;
	Torch.Position = FIntVector(2 * CHUNK_SIZE_X + 3, -3 * CHUNK_SIZE_Y + 4, 6);
	Torch.BlockID = static_cast<uint8>(EBlockType::Torch);
	Sources.Add(Torch);

	FVoxelLightSource Lamp;
	Lamp.Position = FIntVector(2 * CHUNK_SIZE_X + 9, -3 * CHUNK_SIZE_Y + 8, 6);
	Lamp.BlockID = static_cast<uint8>(EBlockType::Electric_Lamp);
	Sources.Add(Lamp);
	Chunk->SetLightSources(Sources);

	const uint8 TorchID = static_cast<uint8>(EBlockType::Torch);
	TestTrue(TEXT("torch found two blocks above"),
		Chunk->HasLightSourceNear(FIntVector(Torch.Position.X, Torch.Position.Y, 8), 3, TorchID));
	TestFalse(TEXT("torch outside the radius"),
		Chunk->HasLightSourceNear(FIntVector(Torch.Position.X, Torch.Position.Y, 10), 3, TorchID));
	TestFalse(TEXT("a lamp is not a torch"),
		Chunk->HasLightSourceNear(Lamp.Position, 2, TorchID));
	TestTrue(TEXT("the lamp is found by its own id"),
		Chunk->HasLightSourceNear(Lamp.Position, 1, static_cast<uint8>(EBlockType::Electric_Lamp)));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
