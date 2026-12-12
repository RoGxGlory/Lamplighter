// LAMPLIGHTER - greedy, collision-only chunk mesher (VOX-04b).
//
// The render mesh carries UVs, tangents, vertex colours and ambient occlusion; feeding it to
// Chaos makes the collision cook proportional to every 1x1 render face. This mesher emits only
// solid faces exposed to a non-solid neighbour, merged into maximal coplanar rectangles, so a
// flat terrain chunk costs a handful of quads instead of thousands of triangles.

#pragma once

#include "CoreMinimal.h"
#include "ChunkActor.h"
#include "World/VoxelChunkSnapshot.h"

class LAMPLIGHTER_API FVoxelCollisionMesher
{
public:
	/**
	 * Build the collision mesh for one chunk snapshot. Safe on a worker thread: reads only the
	 * snapshot, writes only OutCollisionMeshData. Vertices are chunk-local and already scaled.
	 * No UV, tangent or vertex-colour data is produced.
	 */
	static void Generate(const FVoxelChunkSnapshot& Snapshot, FChunkMeshData& OutCollisionMeshData);
};
