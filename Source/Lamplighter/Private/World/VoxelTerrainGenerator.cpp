#include "World/VoxelTerrainGenerator.h"

namespace
{
	FORCEINLINE int32 ColumnIndex(const int32 X, const int32 Y)
	{
		return X + Y * CHUNK_SIZE_X;
	}

	FORCEINLINE int32 BlockIndex(const int32 X, const int32 Y, const int32 Z)
	{
		return X + Y * CHUNK_SIZE_X + Z * CHUNK_SIZE_X * CHUNK_SIZE_Y;
	}
}

bool FVoxelTerrainResult::IsValid() const
{
	const int32 ExpectedBlocks = CHUNK_SIZE_X * CHUNK_SIZE_Y * Height;
	return Height > 0
		&& Blocks.Num() == ExpectedBlocks
		&& ColumnBiomes.Num() == CHUNK_SIZE_X * CHUNK_SIZE_Y
		&& ColumnHeights.Num() == CHUNK_SIZE_X * CHUNK_SIZE_Y;
}

int32 FVoxelTerrainResult::NumBlocks() const
{
	return Blocks.Num();
}

namespace LamplighterTerrain
{
	void SampleBiomeFields(
		const FVoxelTerrainSettings& Settings,
		const int32 WorldX,
		const int32 WorldY,
		float& OutContinental,
		float& OutTemp,
		float& OutMoisture)
	{
		const float WX = static_cast<float>(WorldX);
		const float WY = static_cast<float>(WorldY);

		// Organic border warp. Two octaves give both a broad meander and a fine ragged edge;
		// both are cheap enough to run per generated column and keep the border from reading
		// as a clean curve.
		float SX = WX;
		float SY = WY;
		if (Settings.BiomeBlendWarp > 0.0f)
		{
			SX += Settings.Noise.Fractal2D(WX, WY, 2, 0.018f, 0.5f, 2.0f) * Settings.BiomeBlendWarp;
			SY += Settings.Noise.Fractal2D(WX + 7919.0f, WY + 104729.0f, 2, 0.018f, 0.5f, 2.0f)
				* Settings.BiomeBlendWarp;
		}

		OutContinental = Settings.Noise.Fractal2D(SX, SY, 3, 0.005f, 0.5f, 2.0f);
		OutTemp = Settings.Noise.Fractal2D_01(SX, SY, 3, 0.006f);
		OutMoisture = Settings.Noise.Fractal2D_01(SX + 5000.0f, SY + 5000.0f, 3, 0.006f);

		// Field-space jitter: interlocking lobes along the border. Applied to the shared sample,
		// so block assignment and cross-fade stay on the same contour.
		if (Settings.BiomeBlendNoise > 0.0f)
		{
			const float Jitter =
				Settings.Noise.Fractal2D(WX, WY, 2, 0.055f, 0.5f, 2.0f) * Settings.BiomeBlendNoise;
			OutTemp += Jitter;
			OutMoisture -= Jitter;
		}
	}

	float GetBiomeBlendBand(const FVoxelTerrainSettings& Settings, const int32 WorldX, const int32 WorldY)
	{
		// Vary the fade distance along the border so the gradient is not a uniform ribbon.
		// This band is in field units and only drives the terrain-height ramp; the texture
		// fade width is expressed in blocks (BiomeBlendWidth) inside the weight grid.
		const float WX = static_cast<float>(WorldX);
		const float WY = static_cast<float>(WorldY);
		const float Variation = Settings.Noise.Fractal2D_01(WX + 1301.0f, WY + 7919.0f, 2, 0.035f);
		return FMath::Max(
			Settings.BiomeHeightRamp * FMath::Lerp(0.55f, 1.85f, Variation),
			0.001f);
	}

	EBiomeType ClassifyBiomeFields(const float Continental, const float Temp, const float Moisture)
	{
		if (Continental > 0.35f)
		{
			return EBiomeType::Mountains;
		}
		if (Temp > 0.60f && Moisture < 0.40f)
		{
			return EBiomeType::Desert;
		}
		if (Temp < 0.40f && Moisture > 0.55f)
		{
			return EBiomeType::HorrorForest;
		}
		if (Moisture > 0.50f)
		{
			return EBiomeType::Forest;
		}
		return EBiomeType::Plains;
	}

	float DesertBlendFromFields(
		const FVoxelTerrainSettings& Settings,
		const int32 WorldX,
		const int32 WorldY,
		const float Temp,
		const float Moisture)
	{
		// Signed distance to the exact condition ClassifyBiomeFields() uses for Desert:
		// positive inside, negative outside, zero on the contour.
		const float DesertDist = FMath::Min(Temp - 0.60f, 0.40f - Moisture);
		const float Band = GetBiomeBlendBand(Settings, WorldX, WorldY);

		// 0.5 on the contour, easing to 1 (inside) / 0 (outside) away from it. Identical on
		// both sides of the border, so the terrain height ramps instead of stepping.
		const float T = FMath::SmoothStep(0.0f, Band, FMath::Abs(DesertDist));
		return (DesertDist >= 0.0f) ? (0.5f + 0.5f * T) : (0.5f - 0.5f * T);
	}

	int32 GetTerrainHeight(
		const FVoxelTerrainSettings& Settings,
		const int32 WorldX,
		const int32 WorldY,
		const EBiomeType Biome,
		const float DesertBlend)
	{
		const float WX = static_cast<float>(WorldX);
		const float WY = static_cast<float>(WorldY);

		// Multi-octave natural rolling hills (authentic Minecraft terrain)
		// Frequencies tuned for visible variation within a few chunks:
		//   Continental (0.005): 200-block period -> broad landmass shape
		//   Hills (0.02): 50-block period -> rolling hills every ~50 blocks
		//   Detail (0.06): 17-block period -> block-level surface variation
		const float Continental = Settings.Noise.Fractal2D(WX, WY, 3, 0.005f, 0.5f, 2.0f);
		const float Hills = Settings.Noise.Fractal2D(WX + 1000.0f, WY + 1000.0f, 3, 0.02f, 0.5f, 2.0f);
		const float Detail = Settings.Noise.Fractal2D(WX + 2500.0f, WY + 2500.0f, 2, 0.06f, 0.5f, 2.0f);

		const float BaseHeight = static_cast<float>(Settings.ChunkHeight) * 0.4f;
		float Height = BaseHeight + (Continental * 8.0f) + (Hills * 8.0f) + (Detail * 3.0f);

		// Mountain peaks smoothly elevate in mountain areas
		if (Continental > 0.20f)
		{
			const float MountainRise = FMath::Square((Continental - 0.20f) / 0.80f) * 20.0f;
			Height += MountainRise;
		}

		// Desert flattening, ramped by the smooth desert factor instead of switching on the
		// discrete biome. A hard switch here produced a cliff wherever a desert met another
		// biome, which is what read as a "line" along the border.
		const float DesertT = (DesertBlend >= 0.0f)
			? FMath::Clamp(DesertBlend, 0.0f, 1.0f)
			: ((Biome == EBiomeType::Desert) ? 1.0f : 0.0f);
		if (DesertT > 0.0f)
		{
			Height = FMath::Lerp(Height, BaseHeight + (Continental * 4.0f), 0.5f * DesertT);
		}

		return FMath::Clamp(
			FMath::RoundToInt(Height),
			4,
			FMath::Max(Settings.ChunkHeight - 8, 4));
	}

	void GenerateChunk(
		const FVoxelTerrainSettings& Settings,
		const FChunkCoord& Coord,
		FVoxelTerrainResult& OutResult)
	{
		const int32 Height = FMath::Max(Settings.ChunkHeight, 8);
		OutResult.Height = Height;
		OutResult.Blocks.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y * Height);
		OutResult.ColumnBiomes.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y);
		OutResult.ColumnHeights.SetNumZeroed(CHUNK_SIZE_X * CHUNK_SIZE_Y);

		uint8* Blocks = OutResult.Blocks.GetData();

		for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
		{
			for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
			{
				const int32 WorldX = (Coord.X * CHUNK_SIZE_X) + X;
				const int32 WorldY = (Coord.Y * CHUNK_SIZE_Y) + Y;

				// Sample the shared fields once, then derive both the discrete biome and the
				// smooth desert factor from them so the two can never disagree.
				float Continental = 0.0f;
				float Temp = 0.0f;
				float Moisture = 0.0f;
				SampleBiomeFields(Settings, WorldX, WorldY, Continental, Temp, Moisture);

				const EBiomeType Biome = ClassifyBiomeFields(Continental, Temp, Moisture);
				const float DesertBlend = DesertBlendFromFields(Settings, WorldX, WorldY, Temp, Moisture);
				const int32 TerrainHeight = GetTerrainHeight(Settings, WorldX, WorldY, Biome, DesertBlend);

				const int32 Column = ColumnIndex(X, Y);
				OutResult.ColumnBiomes[Column] = static_cast<uint8>(Biome);
				OutResult.ColumnHeights[Column] = TerrainHeight;

				// Above TerrainHeight the zero-initialized buffer is already air; writing it
				// again cost ~60% of the generation writes at the current terrain heights.
				for (int32 Z = 0; Z <= TerrainHeight; ++Z)
				{
					uint8 BlockID = static_cast<uint8>(EBlockType::Air);
					if (Z == 0)
					{
						// Indestructible bedrock layer at the floor
						BlockID = static_cast<uint8>(EBlockType::Bedrock);
					}
					else if (Z == TerrainHeight)
					{
						// Surface block
						if (Biome == EBiomeType::Desert)
						{
							BlockID = static_cast<uint8>(EBlockType::Sand);
						}
						else if (Biome == EBiomeType::Mountains && Z > static_cast<int32>(Height * 0.65f))
						{
							BlockID = static_cast<uint8>(EBlockType::Stone);
						}
						else
						{
							BlockID = static_cast<uint8>(EBlockType::Grass);
						}
					}
					else if (Z < TerrainHeight && Z >= TerrainHeight - 3)
					{
						// Sub-surface layer
						BlockID = (Biome == EBiomeType::Desert)
							? static_cast<uint8>(EBlockType::Sand)
							: static_cast<uint8>(EBlockType::Dirt);
					}
					else if (Z < TerrainHeight - 3)
					{
						// Deep underground stone
						BlockID = static_cast<uint8>(EBlockType::Stone);
					}

					Blocks[BlockIndex(X, Y, Z)] = BlockID;
				}

				// 3D Worm / Cavern Caves (tubular worm tunnels, strictly underground to
				// preserve the surface)
				if (Settings.bEnableCaves)
				{
					const int32 MaxCaveZ = TerrainHeight - 6;
					if (MaxCaveZ > 6)
					{
						const float WX = static_cast<float>(WorldX);
						const float WY = static_cast<float>(WorldY);

						for (int32 Z = 4; Z <= MaxCaveZ; ++Z)
						{
							const float WZ = static_cast<float>(Z);

							// 3D Worm Cave: intersection of two 3D noise fields forming
							// tubular worm tunnels.
							const float N1 = Settings.Noise.Perlin3D(WX * 0.035f, WY * 0.035f, WZ * 0.035f);
							const float N2 = Settings.Noise.Perlin3D(
								(WX + 317.0f) * 0.035f,
								(WY + 571.0f) * 0.035f,
								(WZ + 193.0f) * 0.035f);

							if ((N1 * N1 + N2 * N2) < 0.0035f)
							{
								Blocks[BlockIndex(X, Y, Z)] = static_cast<uint8>(EBlockType::Air);
							}
						}
					}
				}

				// Stratified Ore Veins
				if (Settings.bEnableOres)
				{
					const float WX = static_cast<float>(WorldX);
					const float WY = static_cast<float>(WorldY);
					for (int32 Z = 1; Z < TerrainHeight - 2; ++Z)
					{
						if (Blocks[BlockIndex(X, Y, Z)] != static_cast<uint8>(EBlockType::Stone))
						{
							continue;
						}

						const float WZ = static_cast<float>(Z);
						uint8 OreID = static_cast<uint8>(EBlockType::Stone);

						// Diamond Ore (Deepest, rare)
						if (Z <= 16
							&& Settings.Noise.Fractal3D(WX * 2.5f, WY * 2.5f, WZ * 2.5f, 2, 0.05f) > 0.74f)
						{
							OreID = static_cast<uint8>(EBlockType::Diamond_Ore);
						}
						// Gold Ore (Medium-deep)
						else if (Z <= 32
							&& Settings.Noise.Fractal3D(WX * 2.0f, WY * 2.0f, WZ * 2.0f + 100.0f, 2, 0.045f) > 0.68f)
						{
							OreID = static_cast<uint8>(EBlockType::Gold_Ore);
						}
						// Iron Ore (Common underground)
						else if (Z <= 55
							&& Settings.Noise.Fractal3D(WX * 1.5f, WY * 1.5f, WZ * 1.5f + 200.0f, 2, 0.038f) > 0.60f)
						{
							OreID = static_cast<uint8>(EBlockType::Iron_Ore);
						}
						// Coal Ore (Abundant across all depths)
						else if (Z <= 60
							&& Settings.Noise.Fractal3D(WX * 1.2f, WY * 1.2f, WZ * 1.2f + 300.0f, 2, 0.032f) > 0.54f)
						{
							OreID = static_cast<uint8>(EBlockType::Coal_Ore);
						}
						// Emerald Ore (Rare, exclusive to mountains)
						else if (Biome == EBiomeType::Mountains && Z >= 20
							&& Settings.Noise.Fractal3D(WX * 3.0f, WY * 3.0f, WZ * 3.0f + 400.0f, 2, 0.06f) > 0.78f)
						{
							OreID = static_cast<uint8>(EBlockType::Emerald_Ore);
						}

						Blocks[BlockIndex(X, Y, Z)] = OreID;
					}
				}
			}
		}
	}
}
