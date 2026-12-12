#include "World/POILayout.h"

namespace
{
	enum : uint8
	{
		BlockAir = 0,
		BlockCobblestone = 3,
		BlockStone = 4,
		BlockWoodLog = 5,
		BlockWoodPlanks = 6,
		BlockTorch = 19,
		BlockBarrel = 20,
		BlockGlass = 21
	};

	uint32 Fnv1aRegionHash(const FIntPoint& RegionCoord, const int32 WorldSeed)
	{
		uint32 Hash = 2166136261u;
		const auto Mix = [&Hash](const uint32 Value)
		{
			Hash = (Hash ^ Value) * 16777619u;
		};
		Mix(static_cast<uint32>(WorldSeed));
		Mix(static_cast<uint32>(RegionCoord.X));
		Mix(static_cast<uint32>(RegionCoord.Y));
		return Hash;
	}

	float ChapelChanceForBiome(const EBiomeType Biome)
	{
		// Weights from `poi-placement.md` §3.3. Biomes without a chapel column return 0.
		switch (Biome)
		{
		case EBiomeType::Plains:       return 0.05f;
		case EBiomeType::Forest:       return 0.10f;
		case EBiomeType::HorrorForest: return 0.30f;
		default:                       return 0.0f;
		}
	}

	int32 MedianOfFive(int32 A, int32 B, int32 C, int32 D, int32 E)
	{
		int32 Values[5] = { A, B, C, D, E };
		for (int32 I = 1; I < 5; ++I)
		{
			const int32 Key = Values[I];
			int32 J = I - 1;
			while (J >= 0 && Values[J] > Key)
			{
				Values[J + 1] = Values[J];
				--J;
			}
			Values[J + 1] = Key;
		}
		return Values[2];
	}

	struct FBuilder
	{
		FPOILayout& Layout;
		FIntVector Pad;

		void Add(const int32 X, const int32 Y, const int32 Z, const uint8 BlockID)
		{
			Layout.Blocks.Add({ FIntVector(Pad.X + X, Pad.Y + Y, Pad.Z + Z), BlockID });
		}

		void Wall(const int32 X, const int32 Y, const int32 Z, const uint8 BlockID = BlockCobblestone)
		{
			Add(X, Y, Z, BlockID);
		}

		void FillBox(
			const int32 X0, const int32 Y0, const int32 Z0,
			const int32 X1, const int32 Y1, const int32 Z1,
			const uint8 BlockID)
		{
			for (int32 X = X0; X <= X1; ++X)
			{
				for (int32 Y = Y0; Y <= Y1; ++Y)
				{
					for (int32 Z = Z0; Z <= Z1; ++Z)
					{
						Add(X, Y, Z, BlockID);
					}
				}
			}
		}
	};

	void BuildChapel(FPOILayout& Layout)
	{
		FBuilder B{ Layout, Layout.PadOrigin };
		constexpr int32 F = LamplighterPOI::ChapelFootprint;
		constexpr int32 Max = F - 1;

		// ---- Nave walls, z 1..11 -------------------------------------------------------
		for (int32 X = 0; X < F; ++X)
		{
			for (int32 Y = 0; Y < F; ++Y)
			{
				const bool bPerimeter = X == 0 || X == Max || Y == 0 || Y == Max;
				if (!bPerimeter)
				{
					continue;
				}

				for (int32 Z = 1; Z <= 11; ++Z)
				{
					// South door (y = 0), 4 blocks wide, 3 high.
					if (Y == 0 && X >= 14 && X <= 17 && Z <= 3)
					{
						continue;
					}
					B.Wall(X, Y, Z);
				}
			}
		}

		// Wooden corner posts.
		for (const FInt32Point Corner : {
			FInt32Point(4, 4), FInt32Point(27, 4), FInt32Point(4, 27), FInt32Point(27, 27) })
		{
			for (int32 Z = 1; Z <= 11; ++Z)
			{
				B.Wall(Corner.X, Corner.Y, Z, BlockWoodLog);
			}
		}

		// Windows: glass at z 6..7, every fourth column/row.
		for (int32 I = 4; I < F - 4; I += 4)
		{
			for (const int32 Z : { 6, 7 })
			{
				if (!(I >= 14 && I <= 17))
				{
					B.Wall(I, 0, Z, BlockGlass);
					B.Wall(I, Max, Z, BlockGlass);
				}
				B.Wall(0, I, Z, BlockGlass);
				B.Wall(Max, I, Z, BlockGlass);
			}
		}

		// ---- Roof and parapet ----------------------------------------------------------
		B.FillBox(0, 0, 12, Max, Max, 12, BlockWoodPlanks);
		for (int32 X = 0; X < F; ++X)
		{
			for (int32 Y = 0; Y < F; ++Y)
			{
				if (X == 0 || X == Max || Y == 0 || Y == Max)
				{
					B.Wall(X, Y, 13);
				}
			}
		}

		// ---- Bell tower: 7x7 from z 13 to 21 ------------------------------------------
		constexpr int32 TowerMin = 12;
		constexpr int32 TowerMax = 18;
		for (int32 X = TowerMin; X <= TowerMax; ++X)
		{
			for (int32 Y = TowerMin; Y <= TowerMax; ++Y)
			{
				const bool bTowerWall = X == TowerMin || X == TowerMax || Y == TowerMin || Y == TowerMax;
				if (!bTowerWall)
				{
					continue;
				}
				for (int32 Z = 13; Z <= 20; ++Z)
				{
					// Open arches at z 16..18 on each face.
					const bool bArch = Z >= 16 && Z <= 18
						&& ((X == 15 || X == 16) || (Y == 15 || Y == 16));
					if (!bArch)
					{
						B.Wall(X, Y, Z);
					}
				}
			}
		}
		B.FillBox(TowerMin, TowerMin, 21, TowerMax, TowerMax, 21, BlockWoodPlanks);
		B.Add(16, 16, 22, BlockTorch); // the only lit landmark on the chapel
		for (const FInt32Point Glass : {
			FInt32Point(15, 16), FInt32Point(17, 16), FInt32Point(16, 15), FInt32Point(16, 17) })
		{
			B.Add(Glass.X, Glass.Y, 22, BlockGlass);
		}

		// ---- Nave furniture ------------------------------------------------------------
		for (const int32 RowY : { 6, 8, 10, 12, 14 })
		{
			for (int32 X = 5; X <= 11; ++X)
			{
				B.Add(X, RowY, 1, BlockWoodPlanks);
			}
			for (int32 X = 20; X <= 26; ++X)
			{
				B.Add(X, RowY, 1, BlockWoodPlanks);
			}
		}

		// Altar dais and altar.
		B.FillBox(13, 25, 1, 18, 29, 1, BlockStone);
		B.FillBox(15, 27, 2, 16, 28, 2, BlockStone);

		// False wall behind the altar, with a 2-block-wide crypt doorway.
		for (int32 X = 12; X <= 19; ++X)
		{
			for (int32 Z = 1; Z <= 4; ++Z)
			{
				if (!(X >= 15 && X <= 16 && Z <= 2))
				{
					B.Wall(X, 30, Z);
				}
			}
		}

		// ---- Crypt: x 8..23, y 8..26, z -6..-2 ----------------------------------------
		B.FillBox(8, 8, -7, 23, 26, -7, BlockCobblestone); // floor
		B.FillBox(8, 8, -2, 23, 26, -2, BlockCobblestone); // ceiling

		for (int32 X = 8; X <= 23; ++X)
		{
			for (int32 Y = 8; Y <= 26; ++Y)
			{
				const bool bWall = X == 8 || X == 23 || Y == 8 || Y == 26;
				if (bWall)
				{
					for (int32 Z = -6; Z <= -3; ++Z)
					{
						// Opening on the north wall for the stair.
						if (Y == 26 && X >= 15 && X <= 16 && Z >= -5 && Z <= -3)
						{
							continue;
						}
						B.Wall(X, Y, Z);
					}
				}
			}
		}

		// Crypt interior air (kept explicit so the foundation pass cannot refill it).
		B.FillBox(9, 9, -6, 22, 25, -3, BlockAir);

		// Stair behind the altar, descending north from y 30 to the crypt.
		for (int32 Step = 0; Step < 5; ++Step)
		{
			const int32 Y = 30 - Step;
			const int32 StepZ = -1 - Step;
			B.FillBox(15, Y, StepZ, 16, Y, StepZ + 2, BlockAir);
			B.FillBox(15, Y, StepZ - 1, 16, Y, StepZ - 1, BlockCobblestone);
		}
		// Connect the last step to the crypt interior.
		B.FillBox(15, 26, -5, 16, 26, -3, BlockAir);

		// ---- Containers and anchors ----------------------------------------------------
		const auto AddContainer = [&B, &Layout](
			const TCHAR* Id,
			const int32 X, const int32 Y, const int32 Z,
			const uint8 BlockID,
			const TArray<FPOIItemStack>& Contents)
		{
			B.Add(X, Y, Z, BlockID);
			FPOIContainerSpec Spec;
			Spec.Id = FName(Id);
			Spec.Voxel = FIntVector(Layout.PadOrigin.X + X, Layout.PadOrigin.Y + Y, Layout.PadOrigin.Z + Z);
			Spec.DefaultContents = Contents;
			Layout.Containers.Add(MoveTemp(Spec));
		};

		AddContainer(TEXT("Journal_Chapel_01"), 14, 28, 2, BlockBarrel, {});
		AddContainer(TEXT("Reliquary"), 10, 10, -5, BlockBarrel, { { 11, 1 }, { 12, 2 } });
		AddContainer(TEXT("CandleCache"), 20, 18, -5, BlockBarrel, { { 19, 6 } });
		AddContainer(TEXT("VestryDesk"), 5, 24, 1, BlockBarrel, { { 8, 1 } });

		Layout.AngelAnchors.Add({ TEXT("Nest_A"), FIntVector(Layout.PadOrigin.X + 20, Layout.PadOrigin.Y + 22, Layout.PadOrigin.Z - 5) });
		Layout.AngelAnchors.Add({ TEXT("Nest_B"), FIntVector(Layout.PadOrigin.X + 10, Layout.PadOrigin.Y + 12, Layout.PadOrigin.Z - 5) });
	}
}

FIntPoint LamplighterPOI::RegionForWorldColumn(const int32 WorldX, const int32 WorldY)
{
	return FIntPoint(
		FMath::FloorToInt(static_cast<double>(WorldX) / static_cast<double>(RegionSize)),
		FMath::FloorToInt(static_cast<double>(WorldY) / static_cast<double>(RegionSize)));
}

const FPOIContainerSpec* LamplighterPOI::FindContainerAtVoxel(
	const FPOILayout& Layout,
	const FIntVector& Voxel)
{
	return Layout.Containers.FindByPredicate(
		[&Voxel](const FPOIContainerSpec& Container)
		{
			return Container.Voxel == Voxel;
		});
}

FName LamplighterPOI::MakeNestId(const FIntPoint& RegionCoord)
{
	return FName(*FString::Printf(TEXT("POI_%d_%d"), RegionCoord.X, RegionCoord.Y));
}

void LamplighterPOI::ComputeCandidate(
	const FIntPoint& RegionCoord,
	const int32 WorldSeed,
	int32& OutWorldX,
	int32& OutWorldY)
{
	const uint32 Hash = Fnv1aRegionHash(RegionCoord, WorldSeed);
	const float JitterX = ((Hash & 0xFFu) / 255.0f * 2.0f - 1.0f) * static_cast<float>(Jitter);
	const float JitterY = (((Hash >> 8) & 0xFFu) / 255.0f * 2.0f - 1.0f) * static_cast<float>(Jitter);
	OutWorldX = RegionCoord.X * RegionSize + RegionSize / 2 + FMath::RoundToInt(JitterX);
	OutWorldY = RegionCoord.Y * RegionSize + RegionSize / 2 + FMath::RoundToInt(JitterY);
}

FPOILayout LamplighterPOI::BuildLayout(
	const FIntPoint& RegionCoord,
	const int32 WorldSeed,
	const int32 ChunkHeight,
	const TFunctionRef<int32(int32, int32)> HeightSampler,
	const TFunctionRef<EBiomeType(int32, int32)> BiomeSampler,
	const bool bForceChapel)
{
	FPOILayout Layout;
	Layout.RegionCoord = RegionCoord;

	const uint32 Hash = Fnv1aRegionHash(RegionCoord, WorldSeed);
	const float JitterX = ((Hash & 0xFFu) / 255.0f * 2.0f - 1.0f) * static_cast<float>(Jitter);
	const float JitterY = (((Hash >> 8) & 0xFFu) / 255.0f * 2.0f - 1.0f) * static_cast<float>(Jitter);

	const int32 CandidateX = RegionCoord.X * RegionSize + RegionSize / 2 + FMath::RoundToInt(JitterX);
	const int32 CandidateY = RegionCoord.Y * RegionSize + RegionSize / 2 + FMath::RoundToInt(JitterY);

	const EBiomeType Biome = BiomeSampler(CandidateX, CandidateY);
	const float Roll = ((Hash >> 16) & 0xFFFFu) / 65535.0f;
	const float Chance = bForceChapel ? 1.0f : ChapelChanceForBiome(Biome);
	if (!bForceChapel && (Chance <= 0.0f || Roll >= Chance))
	{
		return Layout;
	}

	// C1: above sea level. The current generator's sea-level band is around 76-78.
	const int32 CenterHeight = HeightSampler(CandidateX, CandidateY);
	if (CenterHeight <= 8)
	{
		return Layout;
	}

	constexpr int32 Half = ChapelFootprint / 2;
	const int32 H00 = HeightSampler(CandidateX - Half, CandidateY - Half);
	const int32 H10 = HeightSampler(CandidateX + Half, CandidateY - Half);
	const int32 H01 = HeightSampler(CandidateX - Half, CandidateY + Half);
	const int32 H11 = HeightSampler(CandidateX + Half, CandidateY + Half);

	// C2: the pad can be flattened without a cliff.
	const int32 MinCorner = FMath::Min(FMath::Min(H00, H10), FMath::Min(H01, H11));
	const int32 MaxCorner = FMath::Max(FMath::Max(H00, H10), FMath::Max(H01, H11));
	if (MaxCorner - MinCorner > 3)
	{
		return Layout;
	}

	// C3/C4: room below for the crypt foundations and above for the landmark.
	const int32 PadZ = MedianOfFive(H00, H10, H01, H11, CenterHeight);
	if (PadZ - 8 < 4 || PadZ + ChapelLandmarkHeight + 8 > ChunkHeight)
	{
		return Layout;
	}

	Layout.Type = EPOIType::Chapel;
	Layout.PadZ = PadZ;
	Layout.Footprint = ChapelFootprint;
	Layout.Feather = ChapelFeather;
	Layout.PadOrigin = FIntVector(CandidateX - Half, CandidateY - Half, PadZ);

	BuildChapel(Layout);
	return Layout;
}
