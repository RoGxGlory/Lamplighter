#include "World/VoxelLightSources.h"

#include "VoxelDataTypes.h"

void LamplighterLight::ExtractSources(
	const FVoxelChunkSnapshot& Snapshot,
	TArray<FVoxelLightSource>& OutSources)
{
	OutSources.Reset();

	if (!Snapshot.IsValid())
	{
		return;
	}

	int32 MaxSolidZ = 0;
	for (const uint8 ColumnTop : Snapshot.HeightMap)
	{
		MaxSolidZ = FMath::Max(MaxSolidZ, static_cast<int32>(ColumnTop));
	}
	const int32 MaxSourceZ = FMath::Min(Snapshot.Height - 1, MaxSolidZ + 2);

	constexpr uint8 Torch = static_cast<uint8>(EBlockType::Torch);
	constexpr uint8 Lamp = static_cast<uint8>(EBlockType::Electric_Lamp);
	constexpr uint8 Battery = static_cast<uint8>(EBlockType::Battery);
	constexpr uint8 Cable = static_cast<uint8>(EBlockType::Cable);

	for (int32 Z = 0; Z <= MaxSourceZ; ++Z)
	{
		for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
		{
			for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
			{
				const uint8 BlockID = Snapshot.Blocks[
					X + Y * CHUNK_SIZE_X + Z * CHUNK_SIZE_X * CHUNK_SIZE_Y];
				if (BlockID != Torch && BlockID != Lamp && BlockID != Battery && BlockID != Cable)
				{
					continue;
				}

				FVoxelLightSource Source;
				Source.Position = FIntVector(
					Snapshot.Coord.X * CHUNK_SIZE_X + X,
					Snapshot.Coord.Y * CHUNK_SIZE_Y + Y,
					Z);
				Source.BlockID = BlockID;
				OutSources.Add(Source);
			}
		}
	}
}
