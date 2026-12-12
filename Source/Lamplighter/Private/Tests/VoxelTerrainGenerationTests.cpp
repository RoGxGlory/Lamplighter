// LAMPLIGHTER - tests for the worker-safe terrain generator.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Async/ParallelFor.h"
#include "VoxelDataTypes.h"
#include "World/VoxelTerrainGenerator.h"

namespace
{
	FVoxelTerrainSettings MakeSettings(const int32 Seed)
	{
		FVoxelTerrainSettings Settings;
		Settings.Noise.SetSeed(Seed);
		Settings.WorldSeed = Seed;
		return Settings;
	}

	int32 ColumnIndex(const int32 X, const int32 Y)
	{
		return X + Y * CHUNK_SIZE_X;
	}

	int32 BlockIndex(const int32 X, const int32 Y, const int32 Z)
	{
		return X + Y * CHUNK_SIZE_X + Z * CHUNK_SIZE_X * CHUNK_SIZE_Y;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoxelTerrainDeterminismTest,
	"Lamplighter.Voxel.TerrainDeterministic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVoxelTerrainDeterminismTest::RunTest(const FString& Parameters)
{
	const FVoxelTerrainSettings Settings = MakeSettings(4242);

	FVoxelTerrainResult First;
	FVoxelTerrainResult Second;
	LamplighterTerrain::GenerateChunk(Settings, FChunkCoord(3, -7), First);
	LamplighterTerrain::GenerateChunk(Settings, FChunkCoord(3, -7), Second);

	TestTrue(TEXT("first result is valid"), First.IsValid());
	TestTrue(TEXT("second result is valid"), Second.IsValid());
	TestEqual(TEXT("block count"), First.NumBlocks(), Second.NumBlocks());
	TestTrue(TEXT("block buffers match"),
		First.Blocks.Num() == Second.Blocks.Num()
		&& FMemory::Memcmp(First.Blocks.GetData(), Second.Blocks.GetData(), First.Blocks.Num()) == 0);
	TestTrue(TEXT("column biomes match"), First.ColumnBiomes == Second.ColumnBiomes);
	TestTrue(TEXT("column heights match"), First.ColumnHeights == Second.ColumnHeights);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoxelTerrainInvariantsTest,
	"Lamplighter.Voxel.TerrainInvariants",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVoxelTerrainInvariantsTest::RunTest(const FString& Parameters)
{
	const FVoxelTerrainSettings Settings = MakeSettings(1337);
	const FChunkCoord Coords[] = { FChunkCoord(0, 0), FChunkCoord(5, -3), FChunkCoord(-12, 8) };

	const uint8 Air = static_cast<uint8>(EBlockType::Air);
	const uint8 Bedrock = static_cast<uint8>(EBlockType::Bedrock);
	const uint8 Grass = static_cast<uint8>(EBlockType::Grass);
	const uint8 Sand = static_cast<uint8>(EBlockType::Sand);
	const uint8 Stone = static_cast<uint8>(EBlockType::Stone);

	for (const FChunkCoord& Coord : Coords)
	{
		FVoxelTerrainResult Result;
		LamplighterTerrain::GenerateChunk(Settings, Coord, Result);
		if (!TestTrue(FString::Printf(TEXT("chunk (%d,%d) is valid"), Coord.X, Coord.Y), Result.IsValid()))
		{
			continue;
		}

		bool bColumnsValid = true;
		for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
		{
			for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
			{
				const int32 Column = ColumnIndex(X, Y);
				const int32 Height = Result.ColumnHeights[Column];
				if (Height < 4 || Height > Result.Height - 8)
				{
					bColumnsValid = false;
					continue;
				}

				if (Result.Blocks[BlockIndex(X, Y, 0)] != Bedrock)
				{
					bColumnsValid = false;
				}

				const uint8 Surface = Result.Blocks[BlockIndex(X, Y, Height)];
				if (Surface != Grass && Surface != Sand && Surface != Stone)
				{
					bColumnsValid = false;
				}

				if (Height + 1 < Result.Height
					&& Result.Blocks[BlockIndex(X, Y, Height + 1)] != Air)
				{
					bColumnsValid = false;
				}

				const EBiomeType Biome = static_cast<EBiomeType>(Result.ColumnBiomes[Column]);
				if (Biome > EBiomeType::HorrorForest)
				{
					bColumnsValid = false;
				}
			}
		}

		TestTrue(FString::Printf(TEXT("chunk (%d,%d) column invariants"), Coord.X, Coord.Y), bColumnsValid);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoxelTerrainSeedIsolationTest,
	"Lamplighter.Voxel.TerrainSeedIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVoxelTerrainSeedIsolationTest::RunTest(const FString& Parameters)
{
	FVoxelTerrainSettings Settings = MakeSettings(1001);
	FVoxelTerrainResult First;
	LamplighterTerrain::GenerateChunk(Settings, FChunkCoord(2, 2), First);

	// Mutating the settings after a pass must not retroactively change the stored result; the
	// worker owns a private copy.
	Settings.Noise.SetSeed(9001);
	Settings.WorldSeed = 9001;
	FVoxelTerrainResult Second;
	LamplighterTerrain::GenerateChunk(Settings, FChunkCoord(2, 2), Second);

	TestTrue(TEXT("first result is valid"), First.IsValid());
	TestTrue(TEXT("second result is valid"), Second.IsValid());
	TestTrue(TEXT("different seeds produce different terrain"),
		First.Blocks.Num() == Second.Blocks.Num()
		&& FMemory::Memcmp(First.Blocks.GetData(), Second.Blocks.GetData(), First.Blocks.Num()) != 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoxelTerrainParallelDeterminismTest,
	"Lamplighter.Voxel.TerrainParallelDeterministic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVoxelTerrainParallelDeterminismTest::RunTest(const FString& Parameters)
{
	// VOX-04a: the same chunk generated on several workers at once must match the
	// synchronous result byte for byte. This guards the worker-safety promise of
	// FVoxelTerrainSettings (plain copy, const noise sampling).
	const FVoxelTerrainSettings Settings = MakeSettings(777);

	constexpr int32 ChunkCount = 16;
	TArray<FChunkCoord> Coords;
	Coords.Reserve(ChunkCount);

	TArray<FVoxelTerrainResult> Sequential;
	Sequential.SetNum(ChunkCount);

	for (int32 Index = 0; Index < ChunkCount; ++Index)
	{
		Coords.Add(FChunkCoord(Index - 8, (Index % 4) - 2));
		LamplighterTerrain::GenerateChunk(Settings, Coords[Index], Sequential[Index]);
	}

	TArray<FVoxelTerrainResult> Parallel;
	Parallel.SetNum(ChunkCount);
	ParallelFor(ChunkCount, [&Settings, &Coords, &Parallel](const int32 Index)
	{
		LamplighterTerrain::GenerateChunk(Settings, Coords[Index], Parallel[Index]);
	});

	bool bAllMatch = true;
	for (int32 Index = 0; Index < ChunkCount; ++Index)
	{
		if (!Parallel[Index].IsValid()
			|| Parallel[Index].Blocks != Sequential[Index].Blocks
			|| Parallel[Index].ColumnBiomes != Sequential[Index].ColumnBiomes
			|| Parallel[Index].ColumnHeights != Sequential[Index].ColumnHeights)
		{
			bAllMatch = false;
		}
	}

	TestTrue(TEXT("parallel worker results match synchronous generation"), bAllMatch);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
