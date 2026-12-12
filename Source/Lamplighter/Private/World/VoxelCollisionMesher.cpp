#include "World/VoxelCollisionMesher.h"

#include "VoxelDataTypes.h"

namespace
{
	FORCEINLINE bool IsSolidCollisionBlock(const uint8 BlockID)
	{
		// Same classification as the render/collision split: air and torches are not solid.
		return BlockID != 0 && !FBlockHelpers::IsNonSolidBlock(BlockID);
	}

	void EmitQuad(
		FChunkMeshData& Out,
		const FVector& C0,
		const FVector& C1,
		const FVector& C2,
		const FVector& C3,
		const FVector& Normal,
		const bool bPositiveWinding)
	{
		const int32 Start = Out.Vertices.Num();
		Out.Vertices.Add(C0);
		Out.Vertices.Add(C1);
		Out.Vertices.Add(C2);
		Out.Vertices.Add(C3);

		if (bPositiveWinding)
		{
			Out.Triangles.Add(Start + 0);
			Out.Triangles.Add(Start + 2);
			Out.Triangles.Add(Start + 1);

			Out.Triangles.Add(Start + 0);
			Out.Triangles.Add(Start + 3);
			Out.Triangles.Add(Start + 2);
		}
		else
		{
			Out.Triangles.Add(Start + 0);
			Out.Triangles.Add(Start + 1);
			Out.Triangles.Add(Start + 2);

			Out.Triangles.Add(Start + 0);
			Out.Triangles.Add(Start + 2);
			Out.Triangles.Add(Start + 3);
		}

		for (int32 Index = 0; Index < 4; ++Index)
		{
			Out.Normals.Add(Normal);
		}
	}

	void GenerateDirection(
		const FVoxelChunkSnapshot& Snapshot,
		const int32 Axis,
		const int32 Sign,
		FChunkMeshData& Out)
	{
		int32 Extent[3] = { CHUNK_SIZE_X, CHUNK_SIZE_Y, Snapshot.Height };
		const int32 UAxis = (Axis + 1) % 3;
		const int32 VAxis = (Axis + 2) % 3;
		const int32 Width = Extent[UAxis];
		const int32 Height = Extent[VAxis];
		const float Scale = Snapshot.BlockScale;

		TArray<bool> Mask;
		Mask.SetNumUninitialized(Width * Height);

		for (int32 Slice = 0; Slice < Extent[Axis]; ++Slice)
		{
			for (int32 V = 0; V < Height; ++V)
			{
				for (int32 U = 0; U < Width; ++U)
				{
					int32 Position[3] = { 0, 0, 0 };
					Position[Axis] = Slice;
					Position[UAxis] = U;
					Position[VAxis] = V;

					bool bFace = false;
					if (IsSolidCollisionBlock(Snapshot.GetPaddedBlock(Position[0], Position[1], Position[2])))
					{
						int32 Neighbor[3] = { Position[0], Position[1], Position[2] };
						Neighbor[Axis] += Sign;
						bFace = !IsSolidCollisionBlock(Snapshot.GetPaddedBlock(Neighbor[0], Neighbor[1], Neighbor[2]));
					}
					Mask[V * Width + U] = bFace;
				}
			}

			// Greedy rectangles: extend along U, then along V while the full row is covered.
			for (int32 V = 0; V < Height; ++V)
			{
				for (int32 U = 0; U < Width; ++U)
				{
					if (!Mask[V * Width + U])
					{
						continue;
					}

					int32 RectWidth = 1;
					while (U + RectWidth < Width && Mask[V * Width + U + RectWidth])
					{
						++RectWidth;
					}

					int32 RectHeight = 1;
					while (V + RectHeight < Height)
					{
						bool bRowCovered = true;
						for (int32 K = 0; K < RectWidth; ++K)
						{
							if (!Mask[(V + RectHeight) * Width + U + K])
							{
								bRowCovered = false;
								break;
							}
						}
						if (!bRowCovered)
						{
							break;
						}
						++RectHeight;
					}

					for (int32 DV = 0; DV < RectHeight; ++DV)
					{
						for (int32 DU = 0; DU < RectWidth; ++DU)
						{
							Mask[(V + DV) * Width + U + DU] = false;
						}
					}

					const float U0 = U * Scale;
					const float U1 = (U + RectWidth) * Scale;
					const float V0 = V * Scale;
					const float V1 = (V + RectHeight) * Scale;
					const float Plane = (Slice + (Sign > 0 ? 1 : 0)) * Scale;

					auto MakePoint = [&](const float InU, const float InV) -> FVector
					{
						FVector Point(0.0f, 0.0f, 0.0f);
						Point[Axis] = Plane;
						Point[UAxis] = InU;
						Point[VAxis] = InV;
						return Point;
					};

					const FVector C0 = MakePoint(U0, V0);
					const FVector C1 = MakePoint(U1, V0);
					const FVector C2 = MakePoint(U1, V1);
					const FVector C3 = MakePoint(U0, V1);

					FVector Normal(0.0f, 0.0f, 0.0f);
					Normal[Axis] = static_cast<float>(Sign);

					// Match the outward winding regardless of the U/V axis order.
					const FVector Cross = FVector::CrossProduct(C1 - C0, C3 - C0);
					const bool bPositiveWinding = FVector::DotProduct(Cross, Normal) > 0.0f;

					EmitQuad(Out, C0, C1, C2, C3, Normal, bPositiveWinding);
				}
			}
		}
	}
}

void FVoxelCollisionMesher::Generate(
	const FVoxelChunkSnapshot& Snapshot,
	FChunkMeshData& OutCollisionMeshData)
{
	OutCollisionMeshData.Reset();

	if (!Snapshot.IsValid() || Snapshot.PaddedBlocks.Num() == 0)
	{
		return;
	}

	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		GenerateDirection(Snapshot, Axis, -1, OutCollisionMeshData);
		GenerateDirection(Snapshot, Axis, +1, OutCollisionMeshData);
	}
}
