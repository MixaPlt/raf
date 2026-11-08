#pragma once

#include "CoreMinimal.h"
#include "DynamicMesh/DynamicMesh3.h"

class FRafTerrainField;

/** One generated terrain chunk: a square column of the world, from its deepest cave to its highest peak */
struct FRafTerrainChunkMesh
{
	/** Chunk coordinates: the chunk covers X to X+1 and Y to Y+1, times the chunk size */
	FIntPoint Chunk = FIntPoint::ZeroValue;

	/** World position of the chunk's corner. Vertices are relative to it, so the mesh keeps its precision far from the world origin. */
	FVector Origin = FVector::ZeroVector;

	/** The surface, relative to Origin, with normals and UVs. Empty when the chunk is all air or all rock. */
	UE::Geometry::FDynamicMesh3 Mesh;

	/** Number of chunk-sized cubes that were meshed. Cubes of only air or only rock are skipped. */
	int32 CubeCount = 0;

	/** Triangles the mesh refused because they would have made an edge with more than two faces. Each one leaves a small hole. */
	int32 RejectedTriangleCount = 0;

	/** Hash of the vertex positions and triangles, for checking that two machines built the same terrain */
	uint32 Hash = 0;

	/** Seconds the build took */
	double BuildSeconds = 0.0;
};

/** Builds terrain chunk meshes from a FRafTerrainField with marching cubes */
namespace RafTerrainMesher
{
	/**
	 *  Builds the chunk at Chunk. ChunkSize and CellSize are in centimeters, and ChunkSize must be a multiple of CellSize.
	 *  Whole numbers keep every sample position exact, so neighbouring chunks sample the same points on their shared
	 *  faces and meet without cracks. Safe to call on any thread, and the result depends only on the arguments.
	 */
	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, FIntPoint Chunk, int32 ChunkSize, int32 CellSize);
}
